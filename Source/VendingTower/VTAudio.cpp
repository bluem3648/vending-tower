#include "VTAudio.h"

#include "Combat/VTVendingCharacter.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "VTPauseMenuWidget.h"

namespace
{
	const TCHAR* AudioFolder = TEXT("/Game/VendingTower/Audio");
	const TCHAR* WorldAttenuationPath = TEXT("/Game/VendingTower/Audio/ATT_VT_World.ATT_VT_World");

	UVTAudioSubsystem* GetSubsystemFromContext(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		return World ? World->GetSubsystem<UVTAudioSubsystem>() : nullptr;
	}
}

bool UVTAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !IsRunningDedicatedServer() && World->GetNetMode() != NM_DedicatedServer;
}

void UVTAudioSubsystem::Deinitialize()
{
	StopBGM(0.f);
	if (AmbienceComponent)
	{
		AmbienceComponent->Stop();
		AmbienceComponent = nullptr;
	}
	CurrentAmbienceName = NAME_None;
	SoundCache.Empty();
	MissingSounds.Empty();
	Super::Deinitialize();
}

bool UVTAudioSubsystem::HasActiveAudio() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_DedicatedServer && static_cast<bool>(World->GetAudioDevice());
}

USoundBase* UVTAudioSubsystem::GetOrLoadSound(FName SoundName)
{
	if (SoundName.IsNone() || MissingSounds.Contains(SoundName))
	{
		return nullptr;
	}
	if (const TObjectPtr<USoundBase>* Cached = SoundCache.Find(SoundName))
	{
		return Cached->Get();
	}
	const FString NameStr = SoundName.ToString();
	const FString Path = FString::Printf(TEXT("%s/%s.%s"), AudioFolder, *NameStr, *NameStr);
	USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path);
	if (Loaded)
	{
		SoundCache.Add(SoundName, Loaded);
	}
	else
	{
		MissingSounds.Add(SoundName);
	}
	return Loaded;
}

USoundAttenuation* UVTAudioSubsystem::GetOrLoadAttenuation()
{
	if (!bTriedLoadAttenuation)
	{
		bTriedLoadAttenuation = true;
		WorldAttenuation = LoadObject<USoundAttenuation>(nullptr, WorldAttenuationPath);
	}
	return WorldAttenuation.Get();
}

void UVTAudioSubsystem::Play2D(FName SoundName, float Volume, float Pitch)
{
	if (!HasActiveAudio())
	{
		return;
	}
	if (USoundBase* Sound = GetOrLoadSound(SoundName))
	{
		UGameplayStatics::PlaySound2D(GetWorld(), Sound, Volume * VTUserSettings::GetEffectsVolume(), Pitch);
	}
}

void UVTAudioSubsystem::PlayAt(FName SoundName, const FVector& Location, float Volume, float Pitch)
{
	if (!HasActiveAudio())
	{
		return;
	}
	if (USoundBase* Sound = GetOrLoadSound(SoundName))
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, Location, Volume * VTUserSettings::GetEffectsVolume(), Pitch, 0.f, GetOrLoadAttenuation());
	}
}

void UVTAudioSubsystem::PlayBGM(FName SoundName, float Volume, float FadeSeconds)
{
	if (!HasActiveAudio())
	{
		return;
	}
	if (CurrentBGMName == SoundName && BGMComponent && BGMComponent->IsPlaying())
	{
		return;
	}
	StopBGM(0.f);
	USoundBase* Sound = GetOrLoadSound(SoundName);
	if (!Sound)
	{
		return;
	}
	UAudioComponent* Comp = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, false, false);
	if (Comp)
	{
		Comp->bIsUISound = true;
		BGMVolume = Volume;
		Comp->FadeIn(FadeSeconds, Volume * VTUserSettings::GetMusicVolume());
		BGMComponent = Comp;
		CurrentBGMName = SoundName;
	}
}

void UVTAudioSubsystem::StopBGM(float FadeSeconds)
{
	CurrentBGMName = NAME_None;
	if (!IsValid(BGMComponent))
	{
		BGMComponent = nullptr;
		return;
	}
	if (FadeSeconds > 0.01f && BGMComponent->IsPlaying())
	{
		// Keep the component so a phase change can stop a fade-out still in progress.
		BGMComponent->FadeOut(FadeSeconds, 0.f);
		return;
	}
	BGMComponent->Stop();
	BGMComponent->DestroyComponent();
	BGMComponent = nullptr;
}

void UVTAudioSubsystem::PlayAmbience(FName SoundName, float Volume, float FadeSeconds)
{
	if (!HasActiveAudio())
	{
		return;
	}
	if (CurrentAmbienceName == SoundName && AmbienceComponent && AmbienceComponent->IsPlaying())
	{
		return;
	}
	if (AmbienceComponent)
	{
		AmbienceComponent->bAutoDestroy = true;
		AmbienceComponent->FadeOut(0.5f, 0.f);
		AmbienceComponent = nullptr;
		CurrentAmbienceName = NAME_None;
	}
	USoundBase* Sound = GetOrLoadSound(SoundName);
	if (!Sound)
	{
		return;
	}
	UAudioComponent* Comp = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, false, false);
	if (Comp)
	{
		AmbienceVolume = Volume;
		Comp->FadeIn(FadeSeconds, Volume * VTUserSettings::GetEffectsVolume());
		AmbienceComponent = Comp;
		CurrentAmbienceName = SoundName;
	}
}

void UVTAudioSubsystem::ApplyVolumes()
{
	const auto Apply = [](UAudioComponent* Comp, float Volume)
	{
		if (!IsValid(Comp)) return;
		if (Comp->IsPlaying()) Comp->AdjustVolume(0.05f, Volume);
		else if (Volume > 0.f) Comp->FadeIn(0.05f, Volume);   // 0% 로 시작한 소리는 엔진이 틀지 않는다
	};
	if (!CurrentBGMName.IsNone()) Apply(BGMComponent, BGMVolume * VTUserSettings::GetMusicVolume());
	if (!CurrentAmbienceName.IsNone()) Apply(AmbienceComponent, AmbienceVolume * VTUserSettings::GetEffectsVolume());
}

namespace VTAudio
{
	void Play2D(const UObject* WorldContext, FName SoundName, float Volume, float Pitch)
	{
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->Play2D(SoundName, Volume, Pitch);
		}
	}

	void PlayAt(const UObject* WorldContext, FName SoundName, const FVector& Location, float Volume, float Pitch)
	{
		// 탐색 중인 남의 소리(발소리·갈고리)가 호스트에게 들리면 위치가 드러난다
		const AActor* Source = Cast<AActor>(WorldContext);
		const AVTVendingCharacter* Character = Cast<AVTVendingCharacter>(Source);
		if (!Character && Source) Character = Cast<AVTVendingCharacter>(Source->GetOwner());
		if (Character && Character->IsExplorer() && !Character->ShowsEffectsHere())
		{
			return;
		}
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->PlayAt(SoundName, Location, Volume, Pitch);
		}
	}

	void PlayBGM(const UObject* WorldContext, FName SoundName, float Volume, float FadeSeconds)
	{
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->PlayBGM(SoundName, Volume, FadeSeconds);
		}
	}

	void StopBGM(const UObject* WorldContext, float FadeSeconds)
	{
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->StopBGM(FadeSeconds);
		}
	}

	void PlayAmbience(const UObject* WorldContext, FName SoundName, float Volume, float FadeSeconds)
	{
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->PlayAmbience(SoundName, Volume, FadeSeconds);
		}
	}

	FName ItemLandSound(EVTItemKind Kind)
	{
		switch (Kind)
		{
		case EVTItemKind::Snack:       return TEXT("SFX_VT_Land_Snack");
		case EVTItemKind::PetBottle:   return TEXT("SFX_VT_Land_PetBottle");
		case EVTItemKind::GlassBottle: return TEXT("SFX_VT_Land_GlassBottle");
		default:                       return TEXT("SFX_VT_Land_Can");
		}
	}

	FName ItemHitSound(EVTItemKind Kind, bool bHeavy)
	{
		switch (Kind)
		{
		case EVTItemKind::Snack:       return bHeavy ? TEXT("SFX_VT_Heavy_Tower_Snack") : TEXT("SFX_VT_Hit_Tower_Snack");
		case EVTItemKind::PetBottle:   return bHeavy ? TEXT("SFX_VT_Heavy_Tower_PetBottle") : TEXT("SFX_VT_Hit_Tower_PetBottle");
		case EVTItemKind::GlassBottle: return bHeavy ? TEXT("SFX_VT_Heavy_Tower_GlassBottle") : TEXT("SFX_VT_Hit_Tower_GlassBottle");
		default:                       return bHeavy ? TEXT("SFX_VT_Heavy_Tower_Can") : TEXT("SFX_VT_Hit_Tower_Can");
		}
	}

	FName ItemBreakSound(EVTItemKind Kind)
	{
		switch (Kind)
		{
		case EVTItemKind::Snack:       return TEXT("SFX_VT_Break_Snack");
		case EVTItemKind::PetBottle:   return TEXT("SFX_VT_Break_PetBottle");
		case EVTItemKind::GlassBottle: return TEXT("SFX_VT_Break_GlassBottle");
		default:                       return TEXT("SFX_VT_Break_Can");
		}
	}

	FName LandingGradeSound(EVTLandingGrade Grade)
	{
		switch (Grade)
		{
		case EVTLandingGrade::Perfect: return TEXT("SFX_VT_Grade_Perfect");
		case EVTLandingGrade::Good:    return TEXT("SFX_VT_Grade_Good");
		case EVTLandingGrade::Risky:   return TEXT("SFX_VT_Grade_Risky");
		default:                       return TEXT("SFX_VT_Grade_Miss");
		}
	}
}
