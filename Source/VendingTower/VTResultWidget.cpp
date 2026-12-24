#include "VTResultWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/ScaleBox.h"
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
		WidgetTree, TEXT("ResultModal"), 780.f,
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

	// ---- 순위 카드 최대 3장 (1:1 이면 2장, 1:1:1 이면 3장)
	UHorizontalBox* CompareRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CompareRow"));
	for (int32 i = 0; i < 3; ++i)
	{
		FRankCard& RC = RankCards[i];
		RC.Card = MakeCard(WidgetTree, *FString::Printf(TEXT("RankCard_%d"), i), Paper, 22.f, 3.5f, FMargin(16.f, 16.f));
		UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *FString::Printf(TEXT("RankCol_%d"), i));
		RC.Card->SetContent(Col);

		RC.RankText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RankTag_%d"), i), FText::GetEmpty(), 13, CoralDark, Navy, 0, TEXT("ExtraBold"), 0.f);
		AddRow(Col, RC.RankText, 0.f, HAlign_Center);

		RC.NameText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RankName_%d"), i), FText::GetEmpty(), 18, Navy, Navy, 0, TEXT("Bold"), 0.f);
		UScaleBox* NameFit = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), *FString::Printf(TEXT("RankNameFit_%d"), i));   // 긴 이름은 카드 너비에 맞춰 작아진다
		NameFit->SetStretch(EStretch::ScaleToFitX);
		NameFit->SetStretchDirection(EStretchDirection::DownOnly);
		NameFit->AddChild(RC.NameText);
		AddRow(Col, NameFit, 6.f, HAlign_Fill);

		RC.HeightText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RankHeight_%d"), i), FText::GetEmpty(), 22, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
		AddRow(Col, RC.HeightText, 4.f, HAlign_Center);

		RC.WinsText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RankWins_%d"), i), FText::GetEmpty(), 16, CoralDark, Navy, 0, TEXT("ExtraBold"), 0.f);
		RC.WinsText->SetVisibility(ESlateVisibility::Collapsed);
		AddRow(Col, RC.WinsText, 6.f, HAlign_Center);

		UHorizontalBoxSlot* CardSlot = CompareRow->AddChildToHorizontalBox(RC.Card);
		CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		if (i > 0)
		{
			CardSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
	}
	RankCards[2].Card->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Body, CompareRow, 18.f);

	// 하위 호환용 숨김 텍스트 (BindWidgetOptional 유지)
	MyHeightText = MakeCartoonText(WidgetTree, TEXT("MyHeightText"), FText::GetEmpty(), 16, Navy, Navy, 0, TEXT("Regular"), 0.f);
	MyHeightText->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Body, MyHeightText, 0.f);

	OpponentHeightText = MakeCartoonText(WidgetTree, TEXT("OpponentHeightText"), FText::GetEmpty(), 16, NavySoft, Navy, 0, TEXT("Regular"), 0.f);
	OpponentHeightText->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Body, OpponentHeightText, 0.f);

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

FText UVTResultWidget::GetOutcome(const APlayerController* PC, FLinearColor& OutFill, FLinearColor& OutText)
{
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AVTGameState* GS = World ? World->GetGameState<AVTGameState>() : nullptr;
	const bool bFinal = GS && GS->IsSeries() && GS->bSeriesOver;   // 여러 판 승부의 마지막 판이면 우승을 알린다
	const APlayerState* Winner = !GS ? nullptr : bFinal ? GS->SeriesWinner.Get() : GS->WinnerPlayerState.Get();
	if (!Winner)
	{
		OutFill = Mint;
		OutText = Navy;
		return LOCTEXT("Draw", "무승부!");
	}
	if (Winner == PC->PlayerState)
	{
		OutFill = Honey;
		OutText = CoralDark;
		return bFinal ? LOCTEXT("SeriesWin", "최종 승리!") : LOCTEXT("Win", "승리!");
	}
	OutFill = Sky;
	OutText = Navy;   // 글자 테두리가 흰색이라 흰 글자는 안 보인다
	return bFinal ? LOCTEXT("SeriesLose", "최종 패배...") : LOCTEXT("Lose", "패배...");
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

	TArray<const AVTPlayerState*> Players;
	const AVTPlayerState* MyPS = Cast<AVTPlayerState>(Mine);
	const AVTPlayerState* FirstOpponentPS = nullptr;
	for (APlayerState* PS : GS->PlayerArray)
	{
		const AVTPlayerState* VTPS = Cast<AVTPlayerState>(PS);
		if (!VTPS || VTPS->IsOnlyASpectator())
		{
			continue;
		}
		Players.Add(VTPS);
		if (VTPS != Mine && !FirstOpponentPS)
		{
			FirstOpponentPS = VTPS;
		}
	}

	// 순위는 서버가 정한다 (살아남은 사람은 높이순, 탈락한 사람은 늦게 탈락한 순). 기록이 없으면 높이로만
	auto FindRecord = [GS](const AVTPlayerState* PS) -> const FVTTowerRecord*
	{
		return GS->FinalTowers.FindByPredicate([PS](const FVTTowerRecord& R) { return R.PlayerId == PS->GetPlayerId() && R.Rank > 0; });
	};
	Players.Sort([&FindRecord](const AVTPlayerState& A, const AVTPlayerState& B)
	{
		const FVTTowerRecord* RA = FindRecord(&A);
		const FVTTowerRecord* RB = FindRecord(&B);
		if (RA && RB && RA->Rank != RB->Rank)
		{
			return RA->Rank < RB->Rank;
		}
		if (!FMath::IsNearlyEqual(A.TowerHeight, B.TowerHeight))
		{
			return A.TowerHeight > B.TowerHeight;
		}
		return A.GetPlayerId() < B.GetPlayerId();
	});

	const bool bDraw = !GS->WinnerPlayerState;
	FLinearColor TextColor, BannerFill;
	const FText Outcome = GetOutcome(PC, BannerFill, TextColor);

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

	bShownSeriesOver = GS->bSeriesOver;
	if (UTextBlock* Title = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("ResultModal_Title"))))
	{
		Title->SetText(GS->IsSeries()
			? FText::Format(LOCTEXT("RoundTitle", "{0}번째 판 결과"), FText::AsNumber(GS->RoundNumber))
			: LOCTEXT("Title", "경기 결과"));
	}

	const int32 SlotCount = FMath::Clamp(FMath::Max(Players.Num(), GS->MaxMatchPlayers), 1, 3);
	int32 CurrentRank = 1;
	for (int32 i = 0; i < 3; ++i)
	{
		FRankCard& RC = RankCards[i];
		if (!RC.Card)
		{
			continue;
		}
		if (i >= SlotCount)
		{
			RC.Card->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		RC.Card->SetVisibility(ESlateVisibility::Visible);
		if (RC.WinsText)
		{
			RC.WinsText->SetVisibility(GS->IsSeries() && Players.IsValidIndex(i) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			if (Players.IsValidIndex(i)) RC.WinsText->SetText(FText::Format(LOCTEXT("Wins", "{0}승"), FText::AsNumber(Players[i]->RoundWins)));
		}

		if (!Players.IsValidIndex(i))
		{
			RC.Card->SetBrush(RoundedBox(Paper, 22.f, FLinearColor(Muted.R, Muted.G, Muted.B, 0.5f), 2.5f));
			if (RC.RankText)   { RC.RankText->SetText(LOCTEXT("LeftTag", "이탈")); RC.RankText->SetColorAndOpacity(FSlateColor(Muted)); }
			if (RC.NameText)   { RC.NameText->SetText(LOCTEXT("LeftName", "플레이어 없음")); RC.NameText->SetColorAndOpacity(FSlateColor(Muted)); }
			if (RC.HeightText) { RC.HeightText->SetText(FText::FromString(TEXT("-"))); RC.HeightText->SetColorAndOpacity(FSlateColor(Muted)); }
			continue;
		}

		const AVTPlayerState* PS = Players[i];
		const FVTTowerRecord* Record = FindRecord(PS);
		if (Record)
		{
			CurrentRank = Record->Rank;
		}
		else if (i > 0 && !FMath::IsNearlyEqual(PS->TowerHeight, Players[i - 1]->TowerHeight))
		{
			CurrentRank = i + 1;
		}
		const bool bFell = Record ? Record->bEliminated : (GS->bWonByCollapse && FMath::IsNearlyZero(PS->TowerHeight));
		const bool bIsMe = (PS == Mine);
		const bool bIsWinner = (GS->WinnerPlayerState == PS) || (bDraw && CurrentRank == 1);
		const FLinearColor Accent = (CurrentRank == 1 && !bDraw) ? Honey : (bIsMe ? Sky : Navy);
		RC.Card->SetBrush(RoundedBox(bIsWinner ? Cream : Paper, 22.f, Accent, bIsWinner ? 4.5f : 3.f));

		if (RC.RankText)
		{
			FText RankLabel;
			if (bDraw && CurrentRank == 1)
			{
				RankLabel = LOCTEXT("TieFirst", "공동 1위");
			}
			else if (bIsWinner && GS->bWonByCollapse)
			{
				RankLabel = FText::Format(LOCTEXT("RankCollapseWinFmt", "{0}위 · 붕괴 승!"), FText::AsNumber(CurrentRank));
			}
			else if (PS->bStackedNothing)
			{
				RankLabel = FText::Format(LOCTEXT("RankNothingFmt", "{0}위 · 못 쌓음"), FText::AsNumber(CurrentRank));
			}
			else if (!bIsWinner && bFell)
			{
				RankLabel = FText::Format(LOCTEXT("RankCollapsedFmt", "{0}위 · 탑 붕괴"), FText::AsNumber(CurrentRank));
			}
			else
			{
				RankLabel = FText::Format(LOCTEXT("RankFmt", "{0}위"), FText::AsNumber(CurrentRank));
			}
			RC.RankText->SetText(bIsMe
				? FText::Format(LOCTEXT("RankMeFmt", "{0} · 나"), RankLabel)
				: RankLabel);
			RC.RankText->SetColorAndOpacity(FSlateColor(CurrentRank == 1 ? CoralDark : (bIsMe ? Sky : NavySoft)));
		}
		if (RC.NameText)
		{
			const FString DisplayName = PS->GetPlayerName().IsEmpty() ? NSLOCTEXT("VTSession", "Player", "플레이어").ToString() : PS->GetPlayerName();
			RC.NameText->SetText(FText::FromString(DisplayName));
			RC.NameText->SetColorAndOpacity(FSlateColor(Navy));
		}
		if (RC.HeightText)
		{
			RC.HeightText->SetText(FText::Format(LOCTEXT("HeightMeters", "{0} m"), Meters(PS)));
			RC.HeightText->SetColorAndOpacity(FSlateColor(bIsWinner ? CoralDark : Navy));
		}
	}

	if (MyHeightText)
	{
		MyHeightText->SetText(FText::Format(LOCTEXT("Mine", "내 탑  {0} m"), Meters(MyPS)));
	}
	if (OpponentHeightText)
	{
		OpponentHeightText->SetText(FirstOpponentPS
			? FText::Format(LOCTEXT("Opponent", "{0}  {1} m"), FText::FromString(FirstOpponentPS->GetPlayerName()), Meters(FirstOpponentPS))
			: LOCTEXT("OpponentLeft", "상대가 나갔습니다"));
	}

	const bool bAmHost = MyPS ? MyPS->bIsHost : (PC && PC->GetNetMode() != NM_Client);
	if (ReturnButton)
	{
		ReturnButton->SetIsEnabled(bAmHost);
		ApplyButtonColors(ReturnButton, bAmHost ? Coral : Paper, bAmHost ? FLinearColor::White : Muted, 24.f, 4.f);
		if (UTextBlock* Label = Cast<UTextBlock>(ReturnButton->GetContent()))
		{
			Label->SetText(!GS->bSeriesOver
				? (bAmHost ? LOCTEXT("NextHost", "다음 판 시작") : LOCTEXT("NextGuest", "잠시 후 다음 판"))
				: (bAmHost ? LOCTEXT("ReturnHost", "지금 방으로 돌아가기") : LOCTEXT("ReturnGuest", "잠시 후 방으로 복귀")));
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
	if (IsVisible() && GS->bSeriesOver != bShownSeriesOver)
	{
		ShowResult();
		return;
	}
	const int32 Secs = FMath::Max(0, FMath::CeilToInt(GS->GetRemainingTime()));
	CountdownText->SetText(FText::Format(GS->bSeriesOver
		? LOCTEXT("AutoReturn", "{0}초 후 자동으로 방으로 돌아갑니다")
		: LOCTEXT("AutoNext", "{0}초 후 다음 판이 시작됩니다"), FText::AsNumber(Secs)));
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
