#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "VTTypes.h"
#include "VTGameState.generated.h"

class APlayerState;

/** 결과 단계에서 보여줄 탑 하나: 경기가 끝난 순간의 상태. 주인이 나가도 남는다 */
USTRUCT(BlueprintType)
struct FVTTowerRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 PlayerId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	FString PlayerName;

	/** 0 빨강, 1 파랑, 2 초록 */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 Team = 0;

	/** 순위. 도중에 나갔으면 0 */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	FVector Location = FVector::ZeroVector;

	/** 남은 탑 높이(cm) */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	float Height = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	bool bStackedNothing = false;

	/** 싸움 중 탑이 무너져(또는 못 쌓아서) 탈락했는지 */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	bool bEliminated = false;
};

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

	/** 결과 단계에서만 채워진다. 싸움 중에는 상대 탑 위치가 새어 나가지 않게 비워 둔다 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT")
	TArray<FVTTowerRecord> FinalTowers;

	// ---- 여러 판 승부 (3판 2선승) ----
	/** 이만큼 먼저 이기면 우승. 1이면 한 판으로 끝난다 */
	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Series")
	int32 RoundsToWin = 1;

	/** 지금 몇 번째 판인지 (1부터) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT|Series")
	int32 RoundNumber = 1;

	/** 결과 단계에서: 이 판으로 승부가 끝났는지. false 면 결과 뒤에 다음 판이 이어진다 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT|Series")
	bool bSeriesOver = true;

	/** 승부가 끝났을 때의 우승자. 비겼으면 None */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "VT|Series")
	TObjectPtr<APlayerState> SeriesWinner;

	bool IsSeries() const { return RoundsToWin > 1; }

	// ---- 방 정보 (대기실 표시용) ----
	UPROPERTY(ReplicatedUsing = OnRep_RoomInfo, BlueprintReadOnly, Category = "VT|Room")
	FString RoomName;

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
	float ResultTime = 12.f;

	/** 단계 길이가 이만큼이면 시간 제한이 없는 것 (튜토리얼). 남은 시간을 보여주지 않는다 */
	static constexpr float NoTimeLimit = 360000.f;

	/** 이번 단계에 남은 시간(초). 0 아래로는 내려가지 않는다 */
	UFUNCTION(BlueprintPure, Category = "VT")
	float GetRemainingTime() const;

	/** 서버 전용. 게임모드가 부른다 */
	void SetPhase(EVTMatchPhase NewPhase, float Duration);

	/** 서버 전용. 방 정보를 설정하고 복제한다 */
	void SetRoomInfo(const FString& InRoomName, bool bInQuickMatch, int32 InMaxPlayers,
		float InExploreTime, float InStackTime, float InFightTime, float InResultTime);

	/** 방장이 바꿀 수 있는 시간: 0 자리 찾기, 1 쌓기, 2 싸움 */
	static constexpr int32 NumRoomTimes = 3;
	/** 시간 다음 칸은 판 수 (한 판 / 2선승) */
	static constexpr int32 RoomRoundsOption = NumRoomTimes;
	float GetRoomTime(int32 Which) const { return Which == 0 ? ExploreTime : Which == 1 ? StackTime : FightTime; }
	/** Seconds 에서 한 칸 위(+)나 아래(-)로 옮긴 값. 끝에 닿으면 그대로 */
	static float StepRoomTime(int32 Which, float Seconds, int32 Direction);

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
