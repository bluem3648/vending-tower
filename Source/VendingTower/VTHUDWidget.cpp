#include "VTHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"
#include "VTAudio.h"
#include "VTGameState.h"
#include "VTPlayerState.h"
#include "VTTowerInfo.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTHUD"

using namespace VTCartoon;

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

	// ---- 위 가운데: 단계 뱃지 + 남은 시간 스티커 카드
	UBorder* TopCard = MakeCard(WidgetTree, TEXT("TopCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.96f), 28.f, 4.f, FMargin(18.f, 10.f));
	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TopBox"));
	TopCard->SetContent(TopRow);

	UTextBlock* PhaseTxt = nullptr;
	PhaseBadge = MakeBadge(WidgetTree, TEXT("PhaseBadge"), FText::GetEmpty(), Sky, FLinearColor::White, 18, PhaseTxt, FMargin(16.f, 6.f), 2.5f);
	PhaseText = PhaseTxt;
	PhaseText->SetFont(VTWidgetUtils::MakeFont(18, TEXT("ExtraBold")));
	TopRow->AddChildToHorizontalBox(PhaseBadge)->SetVerticalAlignment(VAlign_Center);

	TimeText = MakeCartoonText(WidgetTree, TEXT("TimeText"), FText::GetEmpty(), 34, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	USizeBox* TimeWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TimeWrap"));
	TimeWrap->SetMinDesiredWidth(72.f);
	TimeWrap->SetContent(TimeText);
	UHorizontalBoxSlot* TimeSlot = TopRow->AddChildToHorizontalBox(TimeWrap);
	TimeSlot->SetVerticalAlignment(VAlign_Center);
	TimeSlot->SetPadding(FMargin(14.f, 0.f, 4.f, 0.f));

	if (UCanvasPanelSlot* TopSlot = Root->AddChildToCanvas(TopCard))
	{
		TopSlot->SetAnchors(FAnchors(0.5f, 0.f));
		TopSlot->SetAlignment(FVector2D(0.5f, 0.f));
		TopSlot->SetPosition(FVector2D(0.f, 22.f));
		TopSlot->SetAutoSize(true);
	}

	// ---- 왼쪽 아래: 내 탑 상태 카드 (높이 + 맨 위 HP 게이지)
	TowerCard = MakeCard(WidgetTree, TEXT("TowerCard"), FLinearColor(Paper.R, Paper.G, Paper.B, 0.94f), 22.f, 3.5f, FMargin(20.f, 14.f));
	USizeBox* TowerSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TowerSize"));
	TowerSize->SetWidthOverride(260.f);
	UVerticalBox* Bottom = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TowerBox"));
	TowerSize->SetContent(Bottom);
	TowerCard->SetContent(TowerSize);

	HeightText = MakeCartoonText(WidgetTree, TEXT("HeightText"), FText::GetEmpty(), 24, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	HeightText->SetJustification(ETextJustify::Left);
	AddRow(Bottom, HeightText, 0.f, HAlign_Left);

	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TopHPBarSize"));
	BarSize->SetHeightOverride(14.f);
	TopHPBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("TopHPBar"));
	FProgressBarStyle BarStyle;
	BarStyle.SetBackgroundImage(RoundedBox(FLinearColor::FromSRGBColor(FColor(0xE6, 0xE9, 0xF2)), 7.f, Navy, 2.f));
	BarStyle.SetFillImage(RoundedBox(Mint, 7.f, FLinearColor::Transparent, 0.f));
	TopHPBar->SetWidgetStyle(BarStyle);
	TopHPBar->SetFillColorAndOpacity(Mint);
	TopHPBar->SetPercent(0.f);
	BarSize->SetContent(TopHPBar);
	AddRow(Bottom, BarSize, 8.f);

	TopHPText = MakeCartoonText(WidgetTree, TEXT("TopHPText"), FText::GetEmpty(), 15, NavySoft, Navy, 0, TEXT("Bold"), 0.f);
	TopHPText->SetJustification(ETextJustify::Left);
	AddRow(Bottom, TopHPText, 6.f, HAlign_Left);

	if (UCanvasPanelSlot* TowerSlot = Root->AddChildToCanvas(TowerCard))
	{
		TowerSlot->SetAnchors(FAnchors(0.f, 1.f));
		TowerSlot->SetAlignment(FVector2D(0.f, 1.f));
		TowerSlot->SetPosition(FVector2D(28.f, -26.f));
		TowerSlot->SetAutoSize(true);
	}

	// ---- 오른쪽 아래: 현재 단계 조작 안내 알약
	HintCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ControlHintCard"));
	HintCard->SetBrush(PillBox(FLinearColor(Navy.R, Navy.G, Navy.B, 0.82f), FLinearColor(1.f, 1.f, 1.f, 0.3f), 2.f));
	HintCard->SetPadding(FMargin(18.f, 8.f));
	HintText = MakeCartoonText(WidgetTree, TEXT("ControlHintText"), FText::GetEmpty(), 14, FLinearColor::White, Navy, 0, TEXT("Regular"), 0.f);
	HintCard->SetContent(HintText);
	if (UCanvasPanelSlot* HintSlot = Root->AddChildToCanvas(HintCard))
	{
		HintSlot->SetAnchors(FAnchors(1.f, 1.f));
		HintSlot->SetAlignment(FVector2D(1.f, 1.f));
		HintSlot->SetPosition(FVector2D(-28.f, -26.f));
		HintSlot->SetAutoSize(true);
	}

	// ---- 가운데 위쪽: 단계 전환 배너
	BannerCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerCard"));
	BannerCard->SetBrush(PillBox(Cream, Navy, 4.5f));
	BannerCard->SetPadding(FMargin(32.f, 14.f));
	BannerText = MakeCartoonText(WidgetTree, TEXT("BannerText"), FText::GetEmpty(), 30, Navy, FLinearColor::White, 0, TEXT("ExtraBold"), 0.f);
	BannerCard->SetContent(BannerText);
	BannerCard->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* BannerSlot = Root->AddChildToCanvas(BannerCard))
	{
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.24f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		BannerSlot->SetAutoSize(true);
	}

	// ---- 정중앙: 착지 판정 팝업
	GradeText = MakeCartoonText(WidgetTree, TEXT("GradeText"), FText::GetEmpty(), 64, Honey, FLinearColor::White, 7, TEXT("ExtraBold"), 6.f);
	GradeText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* GradeSlot = Root->AddChildToCanvas(GradeText))
	{
		GradeSlot->SetAnchors(FAnchors(0.5f, 0.48f));
		GradeSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		GradeSlot->SetAutoSize(true);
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

FText UVTHUDWidget::GetControlsHint(EVTMatchPhase Phase) const
{
	switch (Phase)
	{
	case EVTMatchPhase::Explore: return LOCTEXT("HintExplore", "WASD 이동  ·  Space/Ctrl 상하  ·  클릭 위치 확정  ·  ESC 메뉴");
	case EVTMatchPhase::Stack:   return LOCTEXT("HintStack", "좌클릭 / Space  떨어뜨리기  ·  ESC 메뉴");
	case EVTMatchPhase::Fight:   return LOCTEXT("HintFight", "WASD 이동  ·  좌클릭 콤보  ·  우클릭 가드  ·  ESC 메뉴");
	default:                     return FText::GetEmpty();
	}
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
	if (PhaseBadge)
	{
		FLinearColor BadgeFill = Navy;
		FLinearColor BadgeTextColor = FLinearColor::White;
		switch (Phase)
		{
		case EVTMatchPhase::Explore: BadgeFill = Sky; break;
		case EVTMatchPhase::Stack:   BadgeFill = Honey; BadgeTextColor = Navy; break;
		case EVTMatchPhase::Fight:   BadgeFill = Coral; break;
		default:                     BadgeFill = NavySoft; break;
		}
		PhaseBadge->SetBrush(PillBox(BadgeFill, Navy, 2.5f));
		if (PhaseText)
		{
			PhaseText->SetColorAndOpacity(FSlateColor(BadgeTextColor));
		}
	}

	const bool bTimed = (Phase == EVTMatchPhase::Explore || Phase == EVTMatchPhase::Stack || Phase == EVTMatchPhase::Fight || Phase == EVTMatchPhase::Result);
	if (Phase != LastCountdownPhase)
	{
		LastCountdownPhase = Phase;
		LastCountdownSecond = -1;
	}
	if (GS && bTimed)
	{
		const int32 Secs = FMath::CeilToInt(GS->GetRemainingTime());
		if (TimeText)
		{
			TimeText->SetVisibility(ESlateVisibility::HitTestInvisible);
			TimeText->SetText(Secs >= 60
				? FText::FromString(FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60))
				: FText::FromString(FString::Printf(TEXT("%d초"), Secs)));
			TimeText->SetColorAndOpacity(FSlateColor(Secs <= 5 && Phase != EVTMatchPhase::Result ? CoralDark : Navy));
		}
		const int32 Threshold = (Phase == EVTMatchPhase::Fight) ? 10 : ((Phase == EVTMatchPhase::Explore || Phase == EVTMatchPhase::Stack) ? 3 : 0);
		if (Threshold > 0 && Secs >= 1 && Secs <= Threshold && Secs != LastCountdownSecond)
		{
			LastCountdownSecond = Secs;
			const float Pitch = (Secs == 1) ? 1.25f : (Secs == 2 ? 1.15f : (Secs == 3 ? 1.06f : 0.94f));
			const float Vol = (Secs <= 3) ? 0.85f : 0.52f;
			VTAudio::Play2D(this, TEXT("SFX_VT_CountdownTick"), Vol, Pitch);
		}
	}
	else if (TimeText)
	{
		TimeText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (HintCard && HintText)
	{
		const FText Hint = GetControlsHint(Phase);
		HintCard->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		HintText->SetText(Hint);
	}

	const APlayerController* PC = GetOwningPlayer();
	const AVTPlayerState* PS = PC ? PC->GetPlayerState<AVTPlayerState>() : nullptr;
	const bool bHasTower = PS && (Phase == EVTMatchPhase::Stack || Phase == EVTMatchPhase::Fight);

	if (TowerCard)
	{
		TowerCard->SetVisibility(bHasTower ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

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

	if (TopHPText && bHasTower)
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

		const float ClampedMax = FMath::Max(MaxHP, HP);
		const float Ratio = (HP >= 0.f && ClampedMax > 0.f) ? FMath::Clamp(HP / ClampedMax, 0.f, 1.f) : 0.f;
		if (TopHPBar)
		{
			TopHPBar->SetPercent(Ratio);
			TopHPBar->SetFillColorAndOpacity(Ratio > 0.6f ? Mint : (Ratio > 0.3f ? Honey : Coral));
		}
		TopHPText->SetText(HP < 0.f
			? LOCTEXT("NoHP", "맨 위 아이템 없음")
			: FText::Format(LOCTEXT("TopHP", "맨 위 HP {0} / {1}"), FText::AsNumber(FMath::CeilToInt(HP)), FText::AsNumber(FMath::CeilToInt(ClampedMax))));
	}
}

void UVTHUDWidget::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	Refresh();

	const FText Banner = GetPhaseBanner(NewPhase);
	if (!BannerText || Banner.IsEmpty())
	{
		HideBanner();
		return;
	}
	BannerText->SetText(Banner);
	if (BannerCard)
	{
		const FLinearColor Fill = NewPhase == EVTMatchPhase::Fight ? Coral : (NewPhase == EVTMatchPhase::Stack ? Honey : Sky);
		BannerCard->SetBrush(PillBox(Fill, Navy, 4.5f));
		BannerText->SetColorAndOpacity(FSlateColor(NewPhase == EVTMatchPhase::Stack ? Navy : FLinearColor::White));
		BannerCard->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		BannerText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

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
	FLinearColor Color = Honey;
	switch (Grade)
	{
	case EVTLandingGrade::Perfect: Color = Honey; break;
	case EVTLandingGrade::Good:    Color = Mint; break;
	case EVTLandingGrade::Risky:   Color = Sky; break;
	case EVTLandingGrade::Miss:    Color = Coral; break;
	}
	GradeText->SetColorAndOpacity(FSlateColor(Color));
	GradeText->SetText(GetLandingGradeText(Grade));
	GradeText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GradeTimer, FTimerDelegate::CreateUObject(this, &UVTHUDWidget::HideGrade), LandingGradeSeconds, false);
	}
}

void UVTHUDWidget::HideBanner()
{
	if (BannerCard)
	{
		BannerCard->SetVisibility(ESlateVisibility::Collapsed);
	}
	else if (BannerText)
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
	case EVTMatchPhase::WaitingForPlayers: return LOCTEXT("Waiting", "대기실");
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
	case EVTMatchPhase::Explore: return LOCTEXT("BannerExplore", "탑을 세울 곳을 찾으세요!");
	case EVTMatchPhase::Stack:   return LOCTEXT("BannerStack", "타이밍 맞춰 쌓으세요!");
	case EVTMatchPhase::Fight:   return LOCTEXT("BannerFight", "상대 탑을 찾아 부수세요!");
	default:                     return FText::GetEmpty();
	}
}

FText UVTHUDWidget::GetLandingGradeText_Implementation(EVTLandingGrade Grade) const
{
	switch (Grade)
	{
	case EVTLandingGrade::Perfect: return LOCTEXT("Perfect", "PERFECT!");
	case EVTLandingGrade::Good:    return LOCTEXT("Good", "GOOD");
	case EVTLandingGrade::Risky:   return LOCTEXT("Risky", "RISKY");
	case EVTLandingGrade::Miss:    return LOCTEXT("Miss", "MISS");
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
