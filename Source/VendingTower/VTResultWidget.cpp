#include "VTResultWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "VTAudio.h"
#include "VTGameState.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTSessionSubsystem.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTResult"

using namespace VTCartoon;

bool UVTResultWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	SetIsFocusable(true);
	return true;
}

void UVTResultWidget::BuildDefaultLayout()
{
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("ResultModal"), 680.f,
		LOCTEXT("Sub", "MATCH RESULT"),
		LOCTEXT("Title", "경기 결과"),
		Honey, -0.5f, false, 0.58f);

	WidgetTree->RootWidget = Shell.Root;
	UVerticalBox* Body = Shell.Body;

	// ---- 승패 배너
	OutcomeBanner = MakeCard(WidgetTree, TEXT("OutcomeBanner"), Honey, 24.f, 4.f, FMargin(28.f, 18.f));
	OutcomeText = MakeCartoonText(WidgetTree, TEXT("OutcomeText"), FText::GetEmpty(), 54, Navy, FLinearColor::White, 5, TEXT("ExtraBold"), 5.f);
	OutcomeBanner->SetContent(OutcomeText);
	AddRow(Body, OutcomeBanner, 0.f);

	// ---- 탑 높이 비교 카드 2장
	UHorizontalBox* CompareRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CompareRow"));

	MyCard = MakeCard(WidgetTree, TEXT("MyTowerCard"), Paper, 22.f, 3.5f, FMargin(20.f, 18.f));
	UVerticalBox* MyCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MyCol"));
	MyCard->SetContent(MyCol);
	MyCrownText = MakeCartoonText(WidgetTree, TEXT("MyCrownText"), FText::GetEmpty(), 13, CoralDark, Navy, 0, TEXT("ExtraBold"), 0.f);
	AddRow(MyCol, MyCrownText, 0.f, HAlign_Center);
	MyHeightText = MakeCartoonText(WidgetTree, TEXT("MyHeightText"), FText::GetEmpty(), 22, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	AddRow(MyCol, MyHeightText, 6.f, HAlign_Center);
	CompareRow->AddChildToHorizontalBox(MyCard)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	OpponentCard = MakeCard(WidgetTree, TEXT("OppTowerCard"), Paper, 22.f, 3.5f, FMargin(20.f, 18.f));
	UVerticalBox* OppCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OppCol"));
	OpponentCard->SetContent(OppCol);
	OppCrownText = MakeCartoonText(WidgetTree, TEXT("OppCrownText"), FText::GetEmpty(), 13, Sky, Navy, 0, TEXT("ExtraBold"), 0.f);
	AddRow(OppCol, OppCrownText, 0.f, HAlign_Center);
	OpponentHeightText = MakeCartoonText(WidgetTree, TEXT("OpponentHeightText"), FText::GetEmpty(), 22, NavySoft, Navy, 0, TEXT("Bold"), 0.f);
	AddRow(OppCol, OpponentHeightText, 6.f, HAlign_Center);
	UHorizontalBoxSlot* OppSlot = CompareRow->AddChildToHorizontalBox(OpponentCard);
	OppSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	OppSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));

	AddRow(Body, CompareRow, 18.f);

	// ---- 자동 방 복귀 카운트다운
	UBorder* CountdownPill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CountdownPill"));
	CountdownPill->SetBrush(PillBox(Paper, Navy, 2.5f));
	CountdownPill->SetPadding(FMargin(18.f, 8.f));
	CountdownText = MakeCartoonText(WidgetTree, TEXT("CountdownText"), FText::GetEmpty(), 15, NavySoft, Navy, 0, TEXT("Bold"), 0.f);
	CountdownPill->SetContent(CountdownText);
	AddRow(Body, CountdownPill, 18.f, HAlign_Center);

	// ---- 버튼 행
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ResultFooter"));
	UButton* Tmp = nullptr;

	USizeBox* LeaveWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ResultLeaveWrap"));
	LeaveWrap->SetWidthOverride(160.f);
	LeaveWrap->SetContent(MakePillButton(WidgetTree, TEXT("ResultLeaveButton"), LOCTEXT("Leave", "방 나가기"), Paper, Navy, 19, 54.f, 0.f, Tmp, TEXT("Bold"), 16.f, 24.f, 5.f));
	LeaveButton = Tmp;
	Footer->AddChildToHorizontalBox(LeaveWrap);

	UHorizontalBoxSlot* ReturnSlot = Footer->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("ResultReturnButton"), LOCTEXT("Return", "방으로 돌아가기"), Coral, FLinearColor::White, 21, 54.f, 0.f, Tmp, TEXT("ExtraBold"), 20.f, 24.f, 5.f));
	ReturnButton = Tmp;
	ReturnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ReturnSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));

	AddRow(Body, Footer, 18.f);
}

void UVTResultWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ReturnButton) ReturnButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleReturnToRoomClicked);
	if (LeaveButton)  LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(CountdownTimer, FTimerDelegate::CreateUObject(this, &UVTResultWidget::RefreshCountdown), 0.2f, true, 0.f);
	}
}

void UVTResultWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}
	Super::NativeDestruct();
}

void UVTResultWidget::ShowResult()
{
	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* Mine = PC ? PC->PlayerState : nullptr;
	if (!GS)
	{
		return;
	}

	const AVTPlayerState* MyPS = Cast<AVTPlayerState>(Mine);
	const AVTPlayerState* OpponentPS = nullptr;
	for (APlayerState* PS : GS->PlayerArray)
	{
		if (PS != Mine && !PS->IsOnlyASpectator())
		{
			OpponentPS = Cast<AVTPlayerState>(PS);
			break;
		}
	}

	const bool bDraw = !GS->WinnerPlayerState;
	const bool bWin = GS->WinnerPlayerState == Mine;

	FText Outcome;
	FLinearColor TextColor = Navy;
	FLinearColor BannerFill = Mint;
	if (bDraw)
	{
		Outcome = LOCTEXT("Draw", "무승부!");
		BannerFill = Mint;
		TextColor = Navy;
		VTAudio::Play2D(this, TEXT("SFX_VT_Draw"), 0.85f);
	}
	else if (bWin)
	{
		Outcome = LOCTEXT("Win", "승리!");
		BannerFill = Honey;
		TextColor = CoralDark;
		VTAudio::Play2D(this, TEXT("SFX_VT_Win"), 0.85f);
	}
	else
	{
		Outcome = LOCTEXT("Lose", "패배...");
		BannerFill = Sky;
		TextColor = FLinearColor::White;
		VTAudio::Play2D(this, TEXT("SFX_VT_Lose"), 0.85f);
	}

	if (OutcomeBanner) OutcomeBanner->SetBrush(RoundedBox(BannerFill, 24.f, Navy, 4.f));
	if (OutcomeText)
	{
		OutcomeText->SetText(Outcome);
		OutcomeText->SetColorAndOpacity(FSlateColor(TextColor));
	}

	FNumberFormattingOptions OneDecimal;
	OneDecimal.MinimumFractionalDigits = 1;
	OneDecimal.MaximumFractionalDigits = 1;
	auto Meters = [&OneDecimal](const AVTPlayerState* PS) { return FText::AsNumber(PS ? PS->TowerHeight / 100.f : 0.f, &OneDecimal); };

	if (MyCard) MyCard->SetBrush(RoundedBox(bWin ? Cream : Paper, 22.f, bWin ? Honey : Navy, bWin ? 4.5f : 3.f));
	if (OpponentCard) OpponentCard->SetBrush(RoundedBox((!bDraw && !bWin) ? Cream : Paper, 22.f, (!bDraw && !bWin) ? Sky : Navy, (!bDraw && !bWin) ? 4.5f : 3.f));

	if (MyCrownText)
	{
		MyCrownText->SetText(bWin
			? (GS->bWonByCollapse ? LOCTEXT("WinnerCollapseTag", "WIN · 상대 탑 붕괴!") : LOCTEXT("WinnerTag", "WIN · 최고 높이!"))
			: (GS->bWonByCollapse && !bDraw ? LOCTEXT("LoseCollapseTag", "LOSE · 내 탑 붕괴") : LOCTEXT("MyTag", "내 기록")));
	}
	if (OppCrownText)
	{
		OppCrownText->SetText((!bDraw && !bWin)
			? (GS->bWonByCollapse ? LOCTEXT("OppWinnerCollapseTag", "WIN · 내 탑 붕괴로 패배") : LOCTEXT("OppWinnerTag", "WIN · 상대 승리"))
			: LOCTEXT("OppTag", "상대 기록"));
	}

	if (MyHeightText)
	{
		MyHeightText->SetText(FText::Format(LOCTEXT("Mine", "내 탑  {0} m"), Meters(MyPS)));
	}
	if (OpponentHeightText)
	{
		OpponentHeightText->SetText(OpponentPS
			? FText::Format(LOCTEXT("Opponent", "{0}  {1} m"), FText::FromString(OpponentPS->GetPlayerName()), Meters(OpponentPS))
			: LOCTEXT("OpponentLeft", "상대가 나갔습니다"));
	}

	const bool bAmHost = MyPS ? MyPS->bIsHost : (PC && PC->GetNetMode() != NM_Client);
	if (ReturnButton)
	{
		ReturnButton->SetIsEnabled(bAmHost);
		ApplyButtonColors(ReturnButton, bAmHost ? Coral : Paper, bAmHost ? FLinearColor::White : Muted, 24.f, 4.f);
		if (UTextBlock* Label = Cast<UTextBlock>(ReturnButton->GetContent()))
		{
			Label->SetText(bAmHost ? LOCTEXT("ReturnHost", "지금 방으로 돌아가기") : LOCTEXT("ReturnGuest", "잠시 후 방으로 복귀"));
		}
	}

	RefreshCountdown();
}

void UVTResultWidget::RefreshCountdown()
{
	const UWorld* World = GetWorld();
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	if (!CountdownText)
	{
		return;
	}
	if (!GS || GS->CurrentPhase != EVTMatchPhase::Result)
	{
		CountdownText->SetText(FText::GetEmpty());
		return;
	}
	const int32 Secs = FMath::Max(0, FMath::CeilToInt(GS->GetRemainingTime()));
	CountdownText->SetText(FText::Format(LOCTEXT("AutoReturn", "{0}초 후 자동으로 방으로 돌아갑니다"), FText::AsNumber(Secs)));
}

void UVTResultWidget::HandleReturnToRoomClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	if (AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer()))
	{
		if (ReturnButton) ReturnButton->SetIsEnabled(false);
		PC->ServerRequestReturnToRoom();
	}
}

void UVTResultWidget::HandleLeaveClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	if (LeaveButton) LeaveButton->SetIsEnabled(false);
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->LeaveMatch();
		}
	}
}

#undef LOCTEXT_NAMESPACE
