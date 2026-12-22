#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTTypes.h"
#include "VTAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * 월드별 사운드 재생·캐싱 서브시스템.
 * /Game/VendingTower/Audio/<이름> 에셋을 이름으로 로드해 재생하므로
 * 같은 이름의 에셋만 교체하면 코드 수정 없이 사운드를 바꿀 수 있다.
 */
UCLASS()
class VENDINGTOWER_API UVTAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void Play2D(FName SoundName, float Volume = 1.f, float Pitch = 1.f);
	void PlayAt(FName SoundName, const FVector& Location, float Volume = 1.f, float Pitch = 1.f);
	void PlayBGM(FName SoundName, float Volume = 0.28f, float FadeSeconds = 0.6f);
	void StopBGM(float FadeSeconds = 0.5f);
	void PlayAmbience(FName SoundName, float Volume = 0.20f, float FadeSeconds = 1.0f);
	/** 설정의 배경음악·효과음 크기를 이미 나오고 있는 음악과 주변 소리에 적용한다 */
	void ApplyVolumes();
	const UAudioComponent* GetBGM() const { return BGMComponent; }

private:
	USoundBase* GetOrLoadSound(FName SoundName);
	USoundAttenuation* GetOrLoadAttenuation();
	bool HasActiveAudio() const;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USoundBase>> SoundCache;

	TSet<FName> MissingSounds;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> WorldAttenuation;
	bool bTriedLoadAttenuation = false;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BGMComponent;
	FName CurrentBGMName = NAME_None;
	float BGMVolume = 0.f;   // 설정을 곱하기 전 크기

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbienceComponent;
	FName CurrentAmbienceName = NAME_None;
	float AmbienceVolume = 0.f;
};

/** 어느 클래스에서든 한 줄로 사운드를 재생하는 헬퍼 */
namespace VTAudio
{
	void Play2D(const UObject* WorldContext, FName SoundName, float Volume = 1.f, float Pitch = 1.f);
	void PlayAt(const UObject* WorldContext, FName SoundName, const FVector& Location, float Volume = 1.f, float Pitch = 1.f);
	void PlayBGM(const UObject* WorldContext, FName SoundName, float Volume = 0.28f, float FadeSeconds = 0.6f);
	void StopBGM(const UObject* WorldContext, float FadeSeconds = 0.5f);
	void PlayAmbience(const UObject* WorldContext, FName SoundName, float Volume = 0.20f, float FadeSeconds = 1.0f);

	FName ItemLandSound(EVTItemKind Kind);
	FName ItemHitSound(EVTItemKind Kind, bool bHeavy = false);
	FName ItemBreakSound(EVTItemKind Kind);
	FName LandingGradeSound(EVTLandingGrade Grade);
}
