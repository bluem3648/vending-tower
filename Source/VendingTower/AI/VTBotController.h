#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "VTBotNav.h"
#include "../VTTypes.h"
#include "VTBotController.generated.h"

class AVTCranePawn;
class AVTGhostPawn;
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

	/** 사람의 조준선 대신: 스킬과 탑 자리가 향하는 곳 */
	FVector GetAimPoint() const { return AimPoint; }
	void SetAimPoint(const FVector& NewAim) { AimPoint = NewAim; }

	/** 물건을 떨어뜨릴 때 가운데에서 최대 이만큼 빗나간다(cm). 클수록 못한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float DropError = 25.f;

	/** 물건이 준비된 뒤 떨어뜨리기까지 생각하는 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float DropThinkTime = 0.35f;

	/** 던지기 조준이 거리 10m 마다 빗나가는 정도(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float ThrowError = 60.f;

	/** 이 거리 안에서 보이는 상대에게 던진다(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Bot", meta = (ClampMin = "0"))
	float ThrowRange = 1800.f;

protected:
	friend class FVTBotMoveTest;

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
	struct FSpot { FVector Anchor; int32 Node; float Score; };
	TArray<FSpot> Spots;
	TArray<int32> Candidates;
	bool bChoseSpots = false;
	bool bPlaced = false;
	double PhaseStarted = 0.0;

	// ---- 싸움: 돌아다니며 던지기 ----
	void TickFight(AVTVendingCharacter* Fighter);
	void Patrol(AVTVendingCharacter* Fighter);
	AVTVendingCharacter* FindVisibleOpponent(const AVTVendingCharacter* Fighter, float Range) const;
	double NextLookAt = 0.0;
	FVector ThrowMiss = FVector::ZeroVector;
	TWeakObjectPtr<AVTVendingCharacter> ThrowTarget;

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
