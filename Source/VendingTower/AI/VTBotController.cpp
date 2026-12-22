#include "VTBotController.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Pawns/VTCranePawn.h"
#include "../VTPlayerController.h"
#include "Engine/World.h"

AVTBotController::AVTBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = true;
}

void AVTBotController::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	GameplayPhase = NewPhase;
	DropAfter = -1.0;
	if (NewPhase == EVTMatchPhase::Result)
	{
		if (AVTVendingCharacter* Fighter = Cast<AVTVendingCharacter>(GetPawn()))
		{
			Fighter->StopForResult();
		}
	}
}

void AVTBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GameplayPhase == EVTMatchPhase::Stack)
	{
		if (AVTCranePawn* Crane = Cast<AVTCranePawn>(GetPawn()))
		{
			TickStack(Crane);
		}
	}
}

void AVTBotController::TickStack(AVTCranePawn* Crane)
{
	if (!Crane->CanDropNow())
	{
		DropAfter = -1.0;
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Goal = Crane->GetSupportOffset() + DropMiss;
	const float Side = FMath::Sign(Crane->GetSwingOffset() - Goal);
	if (DropAfter < 0.0)
	{
		DropAfter = Now + DropThinkTime;
		// 두 번 더해서 대부분 가운데 근처, 가끔 크게 빗나가게
		DropMiss = 0.5f * DropError * (FMath::FRandRange(-1.f, 1.f) + FMath::FRandRange(-1.f, 1.f));
		LastSide = 0.f;
		return;
	}
	// 흔들리는 물건이 목표를 지나는 순간 떨어뜨린다
	const bool bCrossed = LastSide != 0.f && Side != LastSide;
	LastSide = Side;
	if (bCrossed && Now >= DropAfter)
	{
		Crane->Drop();
	}
}

namespace VTMatch
{
	bool IsPlayer(const AController* Controller)
	{
		return IsValid(Controller) && (Controller->IsA<AVTPlayerController>() || Controller->IsA<AVTBotController>());
	}

	EVTMatchPhase GetPhase(const AController* Controller)
	{
		if (const AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) return Human->GetGameplayPhase();
		if (const AVTBotController* Bot = Cast<AVTBotController>(Controller)) return Bot->GetGameplayPhase();
		return EVTMatchPhase::WaitingForPlayers;
	}

	bool IsLocalHuman(const APawn* Pawn)
	{
		const APlayerController* Human = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		return Human && Human->IsLocalController();
	}

	void MarkTowerHit(AController* Controller, AActor* Tower)
	{
		if (AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) Human->MarkTowerHit(Tower);
	}

	void ShowLandingGrade(AController* Controller, EVTLandingGrade Grade)
	{
		if (AVTPlayerController* Human = Cast<AVTPlayerController>(Controller)) Human->ShowLandingGrade(Grade);
	}
}
