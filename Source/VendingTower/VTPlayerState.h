#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "VTPlayerState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnTowerHeightChanged, float, NewHeight);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTOnRoomPlayerChanged);

/**
 * 플레이어별 탑 정보 및 대기실 준비 상태. 모두에게 복제된다.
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

	/** 쌓기 단계에서 하나도 못 쌓아서 싸움 시작과 함께 탈락했는지 (결과 화면 표시용) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	bool bStackedNothing = false;

	/** 여러 판 승부에서 이긴 판 수 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	int32 RoundWins = 0;

	/** 대기실 준비 완료 여부 */
	UPROPERTY(ReplicatedUsing = OnRep_RoomState, BlueprintReadOnly, Category = "VT|Room")
	bool bIsReady = false;

	/** 방장(리슨 서버 호스트) 여부 */
	UPROPERTY(ReplicatedUsing = OnRep_RoomState, BlueprintReadOnly, Category = "VT|Room")
	bool bIsHost = false;

	/** 서버 전용. 탑 높이가 바뀔 때마다 탑(Tower.OnHeightChanged)이 부른다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "VT")
	void SetTowerHeight(float NewHeight);

	/** 서버 전용. 대기실 준비 상태 변경 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "VT|Room")
	void SetReady(bool bInReady);

	/** 서버 전용. 방장 여부 지정 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "VT|Room")
	void SetHost(bool bInHost);

	/** 탑 높이가 바뀌면 이 기기에서 한 번 (서버 포함) */
	UPROPERTY(BlueprintAssignable, Category = "VT")
	FVTOnTowerHeightChanged OnTowerHeightChanged;

	/** 대기실 준비/방장 상태가 바뀔 때 */
	UPROPERTY(BlueprintAssignable, Category = "VT|Room")
	FVTOnRoomPlayerChanged OnRoomPlayerChanged;

	/** 다음 판을 위해 탑 정보를 지운다 (서버) */
	void ResetTower();

protected:
	UFUNCTION()
	void OnRep_TowerHeight();

	UFUNCTION()
	void OnRep_RoomState();
};
