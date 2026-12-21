#include "VTPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "VTGameState.h"
#include "VTHUDWidget.h"
#include "VTResultWidget.h"
#include "VTSessionSubsystem.h"

void AVTPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
		EnsureWidgets();

		// 늦게 접속해 이미 단계가 진행 중이면 현재 단계로 맞춘다
		if (const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>())
		{
			if (GS->CurrentPhase != EVTMatchPhase::WaitingForPlayers)
			{
				HandlePhaseChanged(GS->CurrentPhase);
			}
		}
	}
}

void AVTPlayerController::EnsureWidgets()
{
	if (!IsLocalController())
	{
		return;
	}

	if (!HUDWidget)
	{
		const TSubclassOf<UVTHUDWidget> Class = HUDWidgetClass ? HUDWidgetClass : TSubclassOf<UVTHUDWidget>(UVTHUDWidget::StaticClass());
		HUDWidget = CreateWidget<UVTHUDWidget>(this, Class);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport(0);
		}
	}

	if (!ResultWidget)
	{
		const TSubclassOf<UVTResultWidget> Class = ResultWidgetClass ? ResultWidgetClass : TSubclassOf<UVTResultWidget>(UVTResultWidget::StaticClass());
		ResultWidget = CreateWidget<UVTResultWidget>(this, Class);
		if (ResultWidget)
		{
			ResultWidget->AddToViewport(10);
			ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void AVTPlayerController::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	EnsureWidgets();

	if (HUDWidget)
	{
		HUDWidget->HandlePhaseChanged(NewPhase);
	}
	if (ResultWidget)
	{
		if (NewPhase == EVTMatchPhase::Result)
		{
			ResultWidget->ShowResult();
			ResultWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	OnPhaseChanged(NewPhase);
}

void AVTPlayerController::ShowLandingGrade(EVTLandingGrade Grade)
{
	if (IsLocalController())
	{
		ShowLandingGradeLocal(Grade);
	}
	else
	{
		ClientShowLandingGrade(Grade);
	}
}

void AVTPlayerController::ClientShowLandingGrade_Implementation(EVTLandingGrade Grade)
{
	ShowLandingGradeLocal(Grade);
}

void AVTPlayerController::ShowLandingGradeLocal(EVTLandingGrade Grade)
{
	EnsureWidgets();
	if (HUDWidget)
	{
		HUDWidget->ShowLandingGrade(Grade);
	}
}

void AVTPlayerController::ClientLeaveMatch_Implementation()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->LeaveMatch();
		}
	}
}
