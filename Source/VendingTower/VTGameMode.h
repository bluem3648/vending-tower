#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "VTTypes.h"
#include "VTGameState.h"
#include "VTGameMode.generated.h"

class AVTBotController;
class AVTGameState;
class AVTPlayerController;
class AVTPlayerState;
class AVTTower;
class AVTVendingCharacter;

/**
 * 단계 진행과 승패 판정. 서버에만 있다.
 * 대기실(방) → 탐색(고스트) → 쌓기(크레인) → 싸움(캐릭터) → 결과 → 대기실(방 복귀)
 *
 * 블루프린트 자식: BP_VT_GameMode. 시간·폰 클래스는 거기 Class Defaults 에서 바꾼다.
 * 테스트용으로 맵 URL 옵션으로 시간을 줄일 수 있다: ?Explore=3?Stack=3?Fight=10?Result=3?AutoStart=1
 */
UCLASS()
class VENDINGTOWER_API AVTGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AVTGameMode();

	// ---- 튜닝 값 (00-공통-규칙 6장) ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float ExploreDuration = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float StackDuration = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float FightDuration = 180.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float ResultDuration = 12.f;

	/** 이 인원이 모이면 시작 가능 (기본 2명) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	int32 PlayersToStart = 2;

	/** 이만큼 먼저 이기면 우승 (?Wins=2). 방장이 대기실에서 1과 2를 바꾼다. 혼자 연습은 늘 한 판 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	int32 RoundsToWin = 1;

	/** 무승부가 이어져도 이만큼 하면 그때 앞선 사람이 우승 */
	static constexpr int32 MaxRounds = 5;

	/** PlayersToStart 중 AI 가 채우는 자리 수 (?Bots=1 로 지정) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot")
	int32 BotCount = 0;

	/** AI 난이도 (?BotLevel=0 쉬움, 1 보통, 2 어려움) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot")
	EVTBotLevel BotLevel = EVTBotLevel::Normal;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot")
	TSubclassOf<AVTBotController> BotControllerClass;

	/** true 면 사람 화면이 첫 AI 를 따라다닌다 (테스트용, ?WatchBot=1) */
	bool bWatchBot = false;

	/** 튜토리얼 한 판 (?Tutorial=1): 혼자, 시간 제한 없이 AVTTutorial 이 단계를 넘긴다 */
	bool bTutorial = false;
	AVTVendingCharacter* GetPracticeDummy() const { return PracticeDummy.Get(); }
	/** 튜토리얼의 마지막: 내 탑에서 먼 곳에 부술 탑을 세운다 */
	AVTTower* SpawnTutorialTower();
	void WatchBot();

	/** true 면 인원이 차면 대기실을 건너뛰고 바로 시작 (?AutoStart=1 로 켤 수 있음) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	bool bAutoStartWhenFull = false;

	// ---- 단계별 폰 (팀원 B) ----
	/** 탐색 단계 폰. 비어 있으면 충돌 없이 나는 SpectatorPawn 을 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> GhostPawnClass;

	/** 쌓기 단계 폰. 비어 있으면 탑 위에 SpectatorPawn 을 띄운다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> CranePawnClass;

	/** 싸움 단계 캐릭터 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> CharacterClass;

	/** 탑 액터 (BP_VT_Tower). 비어 있으면 탑 위치만 기록한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<AActor> TowerClass;

	/** 크레인 폰을 탑 위치에서 얼마나 위에 띄울지(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	float CraneHeightAboveTower = 600.f;

	/** 싸움 시작 때 캐릭터를 자기 탑에서 얼마나 옆에 세울지(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	float CharacterOffsetFromTower = 300.f;

	// ---- 블루프린트/컨트롤러에서 쓸 수 있는 함수 ----
	UFUNCTION(BlueprintPure, Category = "VT")
	EVTMatchPhase GetCurrentPhase() const;

	/** 지금 방에서 매치를 시작할 수 있는지 */
	UFUNCTION(BlueprintPure, Category = "VT|Room")
	bool CanStartMatch() const;

	/** 플레이어의 준비 상태를 변경 (서버) */
	void SetPlayerReady(AVTPlayerController* PC, bool bReady);

	/** 방장이 매치 시작을 요청 (서버) */
	void RequestStartMatch(AVTPlayerController* Requester);

	/** 방장이 대기실에서 자리 찾기(0)·쌓기(1)·싸움(2) 시간이나 판 수(3)를 한 칸 바꾼다 (서버). 방이 있는 동안 유지된다 */
	void RequestStepRoomTime(AVTPlayerController* Requester, int32 Which, int32 Direction);

	/** 방장이 결과 화면을 바로 넘긴다: 승부가 남았으면 다음 판, 끝났으면 방으로 (서버) */
	void RequestReturnToRoom(AVTPlayerController* Requester);

	/** 게임 종료 후 같은 방(대기실)으로 초기화하고 복귀 (서버) */
	UFUNCTION(BlueprintCallable, Category = "VT|Room")
	void ReturnToRoom();

	/** 지금 단계를 바로 끝내고 다음 단계로 (테스트용, 서버) */
	UFUNCTION(BlueprintCallable, Exec, Category = "VT")
	void SkipPhase();

	// AGameModeBase
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

protected:
	void SetPhase(EVTMatchPhase Phase, float Duration, void (AVTGameMode::*Next)());

	void StartMatchInternal();
	void StartExplore();
	void StartStack();
	void StartFight();
	void SpawnPracticeTargets();
	friend class FVTPracticeStackTest;
	friend class FVTSeriesTest;
	TWeakObjectPtr<AVTTower> PracticeStack;
	TWeakObjectPtr<AVTVendingCharacter> PracticeDummy;
	void StartResult();
	/** 결과 화면이 끝났을 때: 다음 판이나 방으로 */
	void FinishMatch();
	void StartNextRound();
	void ResetSeries();
	/** 승부가 끝났는지 다시 따진다. Leaving 은 지금 나가는 중인 사람 */
	void UpdateSeries(const AController* Leaving = nullptr);
	void ClearMatchActors();
	void NotifySessionInProgress(bool bInProgress);

	/** 승자를 정하고 결과 단계로. ForcedWinner 가 있으면 그 사람이 이긴다 (상대가 나가거나 탑이 먼저 무너진 경우) */
	void EnterResult(APlayerState* ForcedWinner, bool bByCollapse = false);

	/** 이번 판의 탑들. 쌓기가 시작될 때 적고, 끝난 순간의 상태로 GameState->FinalTowers 에 넘긴다 */
	struct FMatchTower
	{
		FVTTowerRecord Record;
		TWeakObjectPtr<AActor> Tower;
		TWeakObjectPtr<AVTPlayerState> Player;
	};
	TArray<FMatchTower> MatchTowers;
	void PublishFinalTowers();

	/** 싸움 중 탑이 완전히 무너진 플레이어는 탈락. 마지막 한 명만 남으면 그 사람이 이기고 결과로 (1대1이면 바로, 1대1대1이면 두 명이 탈락해야) */
	UFUNCTION()
	void HandleTowerCollapsed(AVTTower* CollapsedTower);

	/** 하나도 못 쌓은 플레이어는 부서질 탑이 없으므로 싸움이 시작될 때 바로 탈락 */
	void EliminateEmptyTowers();
	/** 탈락하지 않은 사람이 한 명 이하면 결과로 */
	void CheckLastStanding();

	/** 이번 판에서 탑이 무너져 탈락한 플레이어. Step 은 몇 번째로 탈락했는지 (같은 순간에 탈락하면 같은 값) */
	struct FEliminated
	{
		TWeakObjectPtr<APlayerState> Player;
		int32 Step = 0;
	};
	TArray<FEliminated> EliminatedPlayers;
	int32 EliminationStep = 0;
	bool IsEliminated(const APlayerState* PS) const;
	/** 탈락하지 않았으면 0 */
	int32 GetEliminationStep(const APlayerState* PS) const;
	/** 순위: 살아남은 사람이 위, 그 안에서는 탑 높이순. 탈락한 사람은 늦게 탈락할수록 위 */
	int32 ComputeRank(const APlayerState* PS) const;

	/** 싸움이 계속되는 동안 탈락한 플레이어는 탐색 때의 고스트가 되어 보이지 않게 돌아다니며 관전한다 */
	void MakeSpectator(APlayerState* PS);

	AVTGameState* GetVTGameState() const;
	/** 사람과 AI 모두. 사람이 먼저 */
	TArray<AController*> GetMatchPlayers() const;
	bool IsHostController(const AController* PC) const;
	void SpawnBots();

	/** 기존 폰을 지우고 Class 를 Location 에 만들어 빙의시킨다 */
	APawn* SwapPawn(AController* PC, TSubclassOf<APawn> Class, const FVector& Location, const FRotator& Rotation);

	/** 고스트 폰이 고른 탑 위치. 인터페이스가 없으면 폰 아래 바닥 */
	FVector QueryTowerAnchor(APawn* Ghost) const;
	FVector ProjectToGround(const FVector& Location, const AActor* Ignore) const;

public:
	/** A free ground spot around the arena centre (fight start and respawn), facing the centre. */
	FVector FindArenaSpawn(float AngleDeg, FRotator& OutRotation) const;

	FTimerHandle PhaseTimer;
	void (AVTGameMode::*PendingNext)() = nullptr;
	bool bMatchStarted = false;
	FString RoomName;   // 비어 있으면 화면마다 자기 언어로 기본 이름을 보여 준다
	bool bQuickMatch = false;
};
