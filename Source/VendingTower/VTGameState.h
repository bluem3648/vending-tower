#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "VTTypes.h"
#include "VTGameState.generated.h"

class APlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnPhaseChangedSignature, EVTMatchPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTOnRoomInfoChangedSignature);

/**
 * 현재 단계, 단계 종료 시각, 승자, 방 설정 정보. 모두에게 복제된다.
 * 값은 서버(게임모드)만 바꾼다. 클라이언트는 읽기만 한다.
 * 블루프린트 자식: BP_VT_GameState
 */
UCLASS()
class VENDINGTOWER_API AVTGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentPhase, BlueprintReadOnly, Category = "VT")
	EVTMatchPhase CurrentPhase = EVTMatchPhase::WaitingForPlayers;

	/** 서버 시각(GetServerWorldTimeSeconds) 기준으로 이 단계가 끝나는 때 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	float PhaseEndTime = 0.f;

	/** 결과 단계의 승자. 무승부면 None */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	TObjectPtr<APlayerState> WinnerPlayerState;

	/** 상대 탑이 먼저 완전히 무너져서 끝난 경기인지 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	bool bWonByCollapse = false;

	// ---- 방 정보 (대기실 표시용) ----
	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	FString RoomName = TEXT("자판기 타워 대결");

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	bool bQuickMatch = false;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	int32 MaxMatchPlayers = 2;

	/** MaxMatchPlayers 중 AI 자리 수와 난이도 */
	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	int32 BotCount = 0;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	EVTBotLevel BotLevel = EVTBotLevel::Normal;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	float ExploreTime = 20.f;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	float StackTime = 10.f;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	float FightTime = 180.f;

	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	float ResultTime = 8.f;

	/** 이번 단계에 남은 시간(초). 0 아래로는 내려가지 않는다 */
	UFUNCTION(BlueprintPure, Category = "VT")
	float GetRemainingTime() const;

	/** 서버 전용. 게임모드가 부른다 */
	void SetPhase(EVTMatchPhase NewPhase, float Duration);

	/** 서버 전용. 방 정보를 설정하고 복제한다 */
	void SetRoomInfo(const FString& InRoomName, bool bInQuickMatch, int32 InMaxPlayers,
		float InExploreTime, float InStackTime, float InFightTime, float InResultTime);

	/** 단계가 바뀔 때마다 이 기기에서 한 번. 서버(호스트)에서도 불린다 */
	UPROPERTY(BlueprintAssignable, Category = "VT")
	FVTOnPhaseChangedSignature OnPhaseChanged;

	/** 방 설정 정보가 갱신될 때 */
	UPROPERTY(BlueprintAssignable, Category = "VT|Room")
	FVTOnRoomInfoChangedSignature OnRoomInfoChanged;

protected:
	UFUNCTION()
	void OnRep_CurrentPhase();

	UFUNCTION()
	void OnRep_RoomInfo();
};
