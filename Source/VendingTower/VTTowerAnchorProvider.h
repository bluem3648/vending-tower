#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "VTTowerAnchorProvider.generated.h"

UINTERFACE(BlueprintType, meta = (DisplayName = "BPI_VT_TowerAnchorProvider"))
class UVTTowerAnchorProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * 탐색 단계의 고스트 폰(BP_VT_GhostPawn)이 구현한다.
 * 쌓기 단계가 시작될 때 게임모드가 이 함수로 탑을 세울 위치를 묻는다.
 * 구현하지 않은 폰이면 게임모드는 폰 바로 아래 바닥을 쓴다.
 */
class IVTTowerAnchorProvider
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "VT")
	FVector GetTowerAnchor() const;
};
