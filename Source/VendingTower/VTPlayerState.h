#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "VTPlayerState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnTowerHeightChanged, float, NewHeight);

/**
 * 플레이어별 탑 정보. 모두에게 복제된다.
 * 블루프린트 자식: BP_VT_PlayerState
 */
UCLASS()
class VENDINGTOWER_API AVTPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 바닥에서 남은 탑 꼭대기까지(cm). 팀원 B의 탑이 SetTowerHeight 로 써 준다 */
	UPROPERTY(ReplicatedUsing = OnRep_TowerHeight, BlueprintReadOnly, Category = "VT")
	float TowerHeight = 0.f;

	/** 이 플레이어의 탑 (BP_VT_Tower). 쌓기 단계 시작 때 게임모드가 만든다 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	TObjectPtr<AActor> Tower;

	/** 탐색 단계에서 고른 탑 위치 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	FVector TowerAnchor = FVector::ZeroVector;

	/** 서버 전용. 탑 높이가 바뀔 때마다 탑(Tower.OnHeightChanged)이 부른다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "VT")
	void SetTowerHeight(float NewHeight);

	/** 탑 높이가 바뀌면 이 기기에서 한 번 (서버 포함) */
	UPROPERTY(BlueprintAssignable, Category = "VT")
	FVTOnTowerHeightChanged OnTowerHeightChanged;

	/** 다음 판을 위해 탑 정보를 지운다 (서버) */
	void ResetTower();

protected:
	UFUNCTION()
	void OnRep_TowerHeight();
};
