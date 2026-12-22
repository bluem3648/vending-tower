#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "VTBotNav.h"
#include "../VTTypes.h"
#include "VTBotController.generated.h"

class AVTCranePawn;
class AVTGhostPawn;
class AVTTower;
class AVTVendingCharacter;

/**
 * AI 플레이어. 서버에만 있고 PlayerState 를 가져서 사람과 똑같이 한 명으로 센다
 * (탑, 팀 색, 탈락, 승패). 사람과 같은 폰을 같은 규칙으로 조종한다.
 */
UCLASS()
class VENDINGTOWER_API AVTBotController : public AAIController
{
	GENERATED_BODY()

public:
	AVTBotController();
	virtual void Tick(float DeltaSeconds) override;

	EVTMatchPhase GetGameplayPhase() const { return GameplayPhase; }
	/** GameState 가 단계가 바뀔 때 부른다 */
	void HandlePhaseChanged(EVTMatchPhase NewPhase);

	/** 난이도. HP 와 공격력은 사람과 같고 실수·반응·막기만 달라진다 */
	void SetLevel(EVTBotLevel Level);

	/** 사람의 조준선 대신: 스킬과 탑 자리가 향하는 곳 */
	FVector GetAimPoint() const { return AimPoint; }
	void SetAimPoint(const FVector& NewAim) { AimPoint = NewAim; }

	/** 물건을 떨어뜨릴 때 가운데에서 최대 이만큼 빗나간다(cm). 클수록 못한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float DropError = 20.f;

	/** 물건이 준비된 뒤 떨어뜨리기까지 생각하는 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float DropThinkTime = 0.35f;

	/** 던지기 조준이 거리 10m 마다 빗나가는 정도(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float ThrowError = 60.f;

	/** 이 거리 안에서 보이는 상대에게 던진다(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float ThrowRange = 1800.f;

	/** 주먹 사이에 쉬는 시간(초). 클수록 느리게 때린다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float PunchPause = 0.25f;

	/** 스킬과 스킬 사이에 쉬는 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float SkillPause = 1.5f;

	/** 상대가 휘두를 때 막을 확률 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0", ClampMax = "1"))
	float GuardChance = 0.35f;

	/** 둘러보고 할 일을 다시 정하는 간격(초). 반응 속도 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0.05"))
	float LookInterval = 0.3f;

	/** 상대 탑을 알아보는 거리(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float TowerSight = 2500.f;

	/** 탑 자리를 고를 때 그 구역에서 잘 숨는 순서로 앞쪽 얼마까지 볼지. 1이면 눈에 띄는 자리도 고른다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0", ClampMax = "1"))
	float SpotChoice = 0.35f;

	/** 가장 잘 숨는 자리보다 점수가 이만큼 넘게 낮은 자리는 고르지 않는다. 클수록 여러 구역을 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float SpotSlack = 0.6f;

	/** 지붕이나 구조물 위에 쌓을 확률 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0", ClampMax = "1"))
	float HighSpotChance = 0.35f;

protected:
	friend class FVTBotMoveTest;
	friend class FVTBotSpotTest;

	void TickStack(AVTCranePawn* Crane);

	// ---- 이동 ----
	enum class EMove : uint8 { Idle, Moving, Arrived, Failed };
	bool MoveToNode(int32 Node);
	void StopMoving();
	EMove TickMove(AVTVendingCharacter* Body);
	void WalkToward(AVTVendingCharacter* Body, const FVector& Target, float Scale = 1.f);
	void TryDash(AVTVendingCharacter* Body);
	void FinishStep(bool bSuccess);
	/** 막혔을 때 같은 목적지로 다시 길을 찾는다 */
	bool Repath(const AVTVendingCharacter* Body);
	static FVector FeetOf(const ACharacter* Body);

	TArray<FVTBotStep> Path;
	int32 StepIndex = 0;
	int32 GoalNode = INDEX_NONE;
	int32 Repaths = 0;
	double StepStarted = 0.0;
	double LastProgressAt = 0.0;
	double BestDistance = 0.0;
	bool bTookOff = false;       // 이번 걸음에서 발이 떨어졌다
	bool bSecondJump = false;
	bool bHookFired = false;
	bool bHookPulled = false;
	double LandedAt = -1.0;

	// ---- 탐색: 숨길 자리 ----
	void TickExplore(AVTGhostPawn* Ghost);
	float ScoreHidingSpot(const FVector& Anchor) const;
	double HeightAboveFloor(double Z) const;
	TArray<FVector> SpawnEyes;   // 싸움이 시작되는 가운데 자리들의 눈높이
	struct FSpot { FVector Anchor; int32 Node; float Score; };
	/** 맵을 가로세로 셋으로 나눈 아홉 구역 */
	static int32 ZoneOf(const FVector& Point, const FBox2D& Area);
	/** 높이와 구역을 먼저 무작위로 정하고 그 안에서 잘 숨는 자리를 고른다. Taken: 이번 판 다른 AI, Past: 지난 판들 */
	int32 ChooseSpot(const TArray<FSpot>& From, const FBox2D& Area, const TArray<FVector>& Taken, const TArray<FVector>& Past) const;
	TArray<FSpot> Spots;
	FBox2D SpotArea = FBox2D(ForceInit);
	TArray<double> FloorLevels;   // 층마다 바닥 높이, 낮은 층부터
	TArray<int32> Candidates;
	bool bChoseSpots = false;
	bool bPlaced = false;
	double PhaseStarted = 0.0;

	// ---- 싸움 (VTBotFight.cpp) ----
	enum : int32 { SkillDash, SkillThrow, SkillHook };   // AVTVendingCharacter::GetSkillCooldown 순서
	enum class EGoal : uint8 { Search, Tower, Duel, Defend };
	void TickFight(AVTVendingCharacter* Fighter);
	void ResetFight();
	void ChooseGoal(AVTVendingCharacter* Fighter);
	/** 보이는 상대 탑을 기억하고, 눈으로 본 곳을 지운다 */
	void LookAround(const AVTVendingCharacter* Fighter);
	void Search(AVTVendingCharacter* Fighter);
	void AttackTower(AVTVendingCharacter* Fighter, AVTTower* Tower);
	void Duel(AVTVendingCharacter* Fighter, AVTVendingCharacter* Foe);
	void UpdateGuard(AVTVendingCharacter* Fighter, const AVTVendingCharacter* Foe);
	void Punch(AVTVendingCharacter* Fighter, const FVector& At);
	/** 열차가 오면 선로에서 나오거나 선로 앞에서 기다린다. 그러는 중이면 true */
	bool AvoidTrain(AVTVendingCharacter* Fighter);
	/** 던지는 중이면 true */
	bool TickThrow(AVTVendingCharacter* Fighter);
	/** 탑을 때릴 수 있는 가장 빨리 닿는 자리 */
	int32 FindStrikeNode(const AVTVendingCharacter* Fighter, const AVTTower* Tower, bool& bOutNeedsJump) const;
	/** 주먹이 안 닿는 탑에 던질 수 있는 가장 빨리 닿는 자리 */
	int32 FindThrowNode(const AVTVendingCharacter* Fighter, const AVTTower* Tower) const;
	bool CanSee(const AVTVendingCharacter* Fighter, const FVector& Point, const AActor* Target) const;
	AVTVendingCharacter* FindVisibleOpponent(const AVTVendingCharacter* Fighter, float Range) const;
	AVTTower* GetOwnTower() const;
	bool IsEnemyTower(const AVTTower* Tower) const;

	EGoal Plan = EGoal::Search;
	double GoalStarted = 0.0;
	TWeakObjectPtr<AVTTower> GoalTower;
	TSet<TWeakObjectPtr<AVTTower>> KnownTowers;
	TMap<TWeakObjectPtr<AVTTower>, double> SkipTowerUntil;
	TWeakObjectPtr<AVTVendingCharacter> VisibleFoe;
	TArray<int32> Unchecked;
	int32 LastSearchNode = INDEX_NONE;

	TWeakObjectPtr<AVTTower> StrikeTower;
	TSet<int32> BadStrikeNodes;
	int32 StrikeNode = INDEX_NONE;
	bool bStrikeJump = false;
	bool bThrowOnly = false;
	bool bStriking = false;
	float StrikeLife = 0.f;
	double StrikeProgressAt = 0.0;

	FVector ThrowMiss = FVector::ZeroVector;
	TWeakObjectPtr<AActor> ThrowTarget;
	float LastOwnLife = 0.f;
	float LastHealth = 0.f;
	double AlarmUntil = -100.0;
	double HurtAt = -100.0;
	double SeenSwing = 0.0;
	double GuardUntil = 0.0;
	double DuelBreakUntil = 0.0;
	double NextLookAt = 0.0;
	double TrainSeenAt = -100.0;
	double NextSkillAt = 0.0;
	double NextPunchAt = 0.0;
	double NextChaseAt = 0.0;
	double NextJumpAt = 0.0;

	EVTMatchPhase GameplayPhase = EVTMatchPhase::WaitingForPlayers;
	FVector AimPoint = FVector::ZeroVector;

	// 다음에 떨어뜨릴 물건: 언제부터, 얼마나 빗나갈지, 지난 프레임에 목표의 어느 쪽에 있었는지
	double DropAfter = -1.0;
	float DropMiss = 0.f;
	float LastSide = 0.f;
};

/** 사람(AVTPlayerController)과 AI(AVTBotController)를 똑같은 플레이어로 다루는 함수들 */
namespace VTMatch
{
	bool IsPlayer(const AController* Controller);
	EVTMatchPhase GetPhase(const AController* Controller);
	/** 이 기기 앞에 앉은 사람이 조종하는 폰인지. 호스트에서 AI 폰은 IsLocallyControlled 가 true 라서 따로 본다 */
	bool IsLocalHuman(const APawn* Pawn);
	void MarkTowerHit(AController* Controller, AActor* Tower);
	void ShowLandingGrade(AController* Controller, EVTLandingGrade Grade);
}
