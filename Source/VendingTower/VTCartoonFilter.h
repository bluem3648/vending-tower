#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VTCartoonFilter.generated.h"

class APostProcessVolume;

/**
 * 게임/PIE 월드 시작 시 자동으로 애니풍 카툰 포스트 프로세스 필터를 적용하고,
 * 잠금(.umap)된 L_Arena 의 중앙 광장 자판기(Vending_Plaza_0~5)를 런타임에서 제거한다.
 */
UCLASS()
class VENDINGTOWER_API UVTCartoonSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	void ApplyCartoonFilter(UWorld& InWorld);
	void RemoveCenterPlazaVendingMachines(UWorld& InWorld);

	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> CartoonVolume;
};
