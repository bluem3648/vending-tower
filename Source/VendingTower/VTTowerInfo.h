#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "VTTowerInfo.generated.h"

UINTERFACE(BlueprintType, meta = (DisplayName = "BPI_VT_TowerInfo"))
class UVTTowerInfo : public UInterface
{
	GENERATED_BODY()
};

/**
 * 탑(BP_VT_Tower)이 구현한다. HUD 가 맨 위 아이템 HP 를 보여줄 때 쓴다.
 * 구현하지 않으면 HUD 의 HP 칸은 "-" 로 나온다.
 */
class IVTTowerInfo
{
	GENERATED_BODY()

public:
	/** 맨 위 아이템의 현재 HP. 아이템이 없으면 -1 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "VT")
	float GetTopItemHP() const;

	/** 맨 위 아이템의 최대 HP (안정도 보정 후). 아이템이 없으면 -1 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "VT")
	float GetTopItemMaxHP() const;
};
