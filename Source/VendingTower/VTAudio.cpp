#include "VTAudio.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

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
	if (BGMComponent)
	{
		BGMComponent->Stop();
		BGMComponent = nullptr;
	}
	if (AmbienceComponent)
	{
		AmbienceComponent->Stop();
		AmbienceComponent = nullptr;
	}
	if (GhostLoopComponent)
	{
		GhostLoopComponent->Stop();
		GhostLoopComponent = nullptr;
	}
	CurrentBGMName = NAME_None;
	CurrentAmbienceName = NAME_None;
	bGhostLoopActive = false;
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
		UGameplayStatics::PlaySound2D(GetWorld(), Sound, Volume, Pitch);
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
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, Location, Volume, Pitch, 0.f, GetOrLoadAttenuation());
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
	StopBGM(FadeSeconds);
	USoundBase* Sound = GetOrLoadSound(SoundName);
	if (!Sound)
	{
		return;
	}
	UAudioComponent* Comp = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, false, false);
	if (Comp)
	{
		Comp->bIsUISound = true;
		Comp->FadeIn(FadeSeconds, Volume);
		BGMComponent = Comp;
		CurrentBGMName = SoundName;
	}
}

void UVTAudioSubsystem::StopBGM(float FadeSeconds)
{
	if (BGMComponent)
	{
		UAudioComponent* OldComp = BGMComponent;
		BGMComponent = nullptr;
		CurrentBGMName = NAME_None;
		if (FadeSeconds > 0.01f && OldComp->IsPlaying())
		{
			OldComp->bAutoDestroy = true;
			OldComp->FadeOut(FadeSeconds, 0.f);
		}
		else
		{
			OldComp->Stop();
		}
	}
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
		Comp->FadeIn(FadeSeconds, Volume);
		AmbienceComponent = Comp;
		CurrentAmbienceName = SoundName;
	}
}

void UVTAudioSubsystem::SetGhostLoop(bool bActive, float Volume)
{
	if (bGhostLoopActive == bActive)
	{
		return;
	}
	bGhostLoopActive = bActive;
	if (!bActive)
	{
		if (GhostLoopComponent)
		{
			GhostLoopComponent->bAutoDestroy = true;
			GhostLoopComponent->FadeOut(0.25f, 0.f);
			GhostLoopComponent = nullptr;
		}
		return;
	}
	if (!HasActiveAudio())
	{
		return;
	}
	if (USoundBase* Sound = GetOrLoadSound(TEXT("SFX_VT_GhostHover")))
	{
		UAudioComponent* Comp = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, false, false);
		if (Comp)
		{
			Comp->FadeIn(0.25f, Volume);
			GhostLoopComponent = Comp;
		}
	}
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

	void SetGhostLoop(const UObject* WorldContext, bool bActive, float Volume)
	{
		if (UVTAudioSubsystem* Sub = GetSubsystemFromContext(WorldContext))
		{
			Sub->SetGhostLoop(bActive, Volume);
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
