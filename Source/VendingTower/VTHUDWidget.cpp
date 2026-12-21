#include "VTHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "VTGameState.h"
#include "VTPlayerState.h"
#include "VTTowerInfo.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTHUD"

bool UVTHUDWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return true;
}

void UVTHUDWidget::BuildDefaultLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// 위 가운데: 단계 + 남은 시간
	UVerticalBox* Top = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TopBox"));
	PhaseText = VTWidgetUtils::MakeText(WidgetTree, TEXT("PhaseText"), FText::GetEmpty(), 28);
	TimeText = VTWidgetUtils::MakeText(WidgetTree, TEXT("TimeText"), FText::GetEmpty(), 40, FLinearColor(1.f, 0.85f, 0.2f));
	Top->AddChildToVerticalBox(PhaseText)->SetHorizontalAlignment(HAlign_Center);
	Top->AddChildToVerticalBox(TimeText)->SetHorizontalAlignment(HAlign_Center);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Top))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 0.f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.f));
		CanvasSlot->SetPosition(FVector2D(0.f, 24.f));
		CanvasSlot->SetAutoSize(true);
	}

	// 왼쪽 아래: 내 탑
	UVerticalBox* Bottom = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TowerBox"));
	HeightText = VTWidgetUtils::MakeText(WidgetTree, TEXT("HeightText"), FText::GetEmpty(), 24);
	TopHPText = VTWidgetUtils::MakeText(WidgetTree, TEXT("TopHPText"), FText::GetEmpty(), 20, FLinearColor(0.6f, 1.f, 0.6f));
	HeightText->SetJustification(ETextJustify::Left);
	TopHPText->SetJustification(ETextJustify::Left);
	Bottom->AddChildToVerticalBox(HeightText);
	Bottom->AddChildToVerticalBox(TopHPText);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Bottom))
	{
		CanvasSlot->SetAnchors(FAnchors(0.f, 1.f));
		CanvasSlot->SetAlignment(FVector2D(0.f, 1.f));
		CanvasSlot->SetPosition(FVector2D(32.f, -32.f));
		CanvasSlot->SetAutoSize(true);
	}

	// 가운데 위쪽: 단계 배너
	BannerText = VTWidgetUtils::MakeText(WidgetTree, TEXT("BannerText"), FText::GetEmpty(), 36);
	BannerText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(BannerText))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 0.3f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CanvasSlot->SetAutoSize(true);
	}

	// 정중앙: 착지 판정
	GradeText = VTWidgetUtils::MakeText(WidgetTree, TEXT("GradeText"), FText::GetEmpty(), 64, FLinearColor(1.f, 0.4f, 0.2f));
	GradeText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(GradeText))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CanvasSlot->SetAutoSize(true);
	}
}

void UVTHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	// Tick 대신 0.1초마다 갱신
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::Refresh), 0.1f, true, 0.f);
	}
}

void UVTHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
		World->GetTimerManager().ClearTimer(BannerTimer);
		World->GetTimerManager().ClearTimer(GradeTimer);
	}
	Super::NativeDestruct();
}

void UVTHUDWidget::Refresh()
{
	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const EVTMatchPhase Phase = GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;

	if (PhaseText)
	{
		PhaseText->SetText(GetPhaseName(Phase));
	}

	const bool bTimed = Phase != EVTMatchPhase::WaitingForPlayers;
	if (TimeText)
	{
		TimeText->SetVisibility(bTimed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (GS && bTimed)
		{
			TimeText->SetText(FText::AsNumber(FMath::CeilToInt(GS->GetRemainingTime())));
		}
	}

	const APlayerController* PC = GetOwningPlayer();
	const AVTPlayerState* PS = PC ? PC->GetPlayerState<AVTPlayerState>() : nullptr;
	const bool bHasTower = PS && (Phase == EVTMatchPhase::Stack || Phase == EVTMatchPhase::Fight);

	if (HeightText)
	{
		HeightText->SetVisibility(bHasTower ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasTower)
		{
			FNumberFormattingOptions OneDecimal;
			OneDecimal.MinimumFractionalDigits = 1;
			OneDecimal.MaximumFractionalDigits = 1;
			HeightText->SetText(FText::Format(LOCTEXT("Height", "내 탑 {0} m"), FText::AsNumber(PS->TowerHeight / 100.f, &OneDecimal)));
		}
	}

	if (TopHPText)
	{
		TopHPText->SetVisibility(bHasTower ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasTower)
		{
			float HP = -1.f;
			float MaxHP = -1.f;
			AActor* Tower = PS->Tower;
			if (const AVTTower* VTTower = Cast<AVTTower>(Tower))
			{
				if (const AVTStackItem* Top = VTTower->GetTopItem())
				{
					HP = Top->GetCurrentHP();
					MaxHP = Top->GetMaxHP();
				}
			}
			else if (Tower && Tower->GetClass()->ImplementsInterface(UVTTowerInfo::StaticClass()))
			{
				HP = IVTTowerInfo::Execute_GetTopItemHP(Tower);
				MaxHP = IVTTowerInfo::Execute_GetTopItemMaxHP(Tower);
			}
			TopHPText->SetText(HP < 0.f
				? LOCTEXT("NoHP", "맨 위 HP -")
				: FText::Format(LOCTEXT("TopHP", "맨 위 HP {0} / {1}"), FText::AsNumber(FMath::CeilToInt(HP)), FText::AsNumber(FMath::CeilToInt(FMath::Max(MaxHP, HP)))));
		}
	}
}

void UVTHUDWidget::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	Refresh();

	const FText Banner = GetPhaseBanner(NewPhase);
	if (!BannerText || Banner.IsEmpty())
	{
		return;
	}
	BannerText->SetText(Banner);
	BannerText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BannerTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::HideBanner), BannerSeconds, false);
	}
}

void UVTHUDWidget::ShowLandingGrade(EVTLandingGrade Grade)
{
	if (!GradeText)
	{
		return;
	}
	GradeText->SetText(GetLandingGradeText(Grade));
	GradeText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GradeTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::HideGrade), LandingGradeSeconds, false);
	}
}

void UVTHUDWidget::HideBanner()
{
	if (BannerText)
	{
		BannerText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UVTHUDWidget::HideGrade()
{
	if (GradeText)
	{
		GradeText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

FText UVTHUDWidget::GetPhaseName_Implementation(EVTMatchPhase Phase) const
{
	switch (Phase)
	{
	case EVTMatchPhase::WaitingForPlayers: return LOCTEXT("Waiting", "상대를 기다리는 중");
	case EVTMatchPhase::Explore:           return LOCTEXT("Explore", "탐색");
	case EVTMatchPhase::Stack:             return LOCTEXT("Stack", "쌓기");
	case EVTMatchPhase::Fight:             return LOCTEXT("Fight", "싸움");
	case EVTMatchPhase::Result:            return LOCTEXT("Result", "결과");
	}
	return FText::GetEmpty();
}

FText UVTHUDWidget::GetPhaseBanner_Implementation(EVTMatchPhase Phase) const
{
	switch (Phase)
	{
	case EVTMatchPhase::Explore: return LOCTEXT("BannerExplore", "탑을 세울 곳을 찾으세요");
	case EVTMatchPhase::Stack:   return LOCTEXT("BannerStack", "쌓으세요!");
	case EVTMatchPhase::Fight:   return LOCTEXT("BannerFight", "상대 탑을 찾아 부수세요!");
	default:                     return FText::GetEmpty();
	}
}

FText UVTHUDWidget::GetLandingGradeText_Implementation(EVTLandingGrade Grade) const
{
	switch (Grade)
	{
	case EVTLandingGrade::Perfect: return LOCTEXT("Perfect", "딱!");
	case EVTLandingGrade::Good:    return LOCTEXT("Good", "보통");
	case EVTLandingGrade::Risky:   return LOCTEXT("Risky", "아슬아슬");
	case EVTLandingGrade::Miss:    return LOCTEXT("Miss", "빗나감");
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
