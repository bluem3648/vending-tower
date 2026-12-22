#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "../VTTypes.h"
#include "VTBotController.generated.h"

class AVTCranePawn;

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

protected:
	void TickStack(AVTCranePawn* Crane);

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
