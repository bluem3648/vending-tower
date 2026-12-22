#include "VTFindRoomWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "Styling/SlateTypes.h"
#include "VTAudio.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTFindRoom"

using namespace VTCartoon;

void UVTRoomRowProxy::HandleClicked()
{
	if (UVTFindRoomWidget* Widget = Owner.Get())
	{
		Widget->SelectRow(RowIndex);
	}
}

bool UVTFindRoomWidget::Initialize()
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

void UVTFindRoomWidget::BuildDefaultLayout()
{
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("FindModal"), 940.f,
		LOCTEXT("Sub", "FIND ROOM"),
		LOCTEXT("Title", "방 찾기"),
		Sky, 0.f, true, 0.62f);

	WidgetTree->RootWidget = Shell.Root;
	CloseButton = Shell.CloseButton;
	UVerticalBox* Body = Shell.Body;

	// ---- 상단 툴바: 네트워크 뱃지 / 방 개수 / 새로고침
	UHorizontalBox* Toolbar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FindToolbar"));

	UTextBlock* NetTxt = nullptr;
	NetworkBadge = MakeBadge(WidgetTree, TEXT("FindNetBadge"), LOCTEXT("LAN", "LAN 모드"), Cream, Navy, 14, NetTxt, FMargin(14.f, 6.f), 2.5f);
	NetworkBadgeText = NetTxt;
	UHorizontalBoxSlot* NetSlot = Toolbar->AddChildToHorizontalBox(NetworkBadge);
	NetSlot->SetVerticalAlignment(VAlign_Center);

	UTextBlock* CountTxt = nullptr;
	UBorder* CountBadge = MakeBadge(WidgetTree, TEXT("FindCountBadge"), LOCTEXT("SearchingCount", "검색 준비"), Paper, Navy, 14, CountTxt, FMargin(14.f, 6.f), 2.5f);
	CountBadgeText = CountTxt;
	UHorizontalBoxSlot* CountSlot = Toolbar->AddChildToHorizontalBox(CountBadge);
	CountSlot->SetVerticalAlignment(VAlign_Center);
	CountSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));

	UHorizontalBoxSlot* SpacerSlot = Toolbar->AddChildToHorizontalBox(WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ToolbarGap")));
	SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Cast<UBorder>(SpacerSlot->Content)->SetBrushColor(FLinearColor::Transparent);

	UButton* Tmp = nullptr;
	USizeBox* RefreshWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RefreshWrap"));
	RefreshWrap->SetWidthOverride(150.f);
	RefreshWrap->SetContent(MakePillButton(WidgetTree, TEXT("RefreshRoomsButton"), LOCTEXT("Refresh", "새로고침"), Sky, FLinearColor::White, 17, 44.f, 0.f, Tmp, TEXT("Bold"), 16.f, 18.f, 4.f));
	RefreshButton = Tmp;
	Toolbar->AddChildToHorizontalBox(RefreshWrap);

	AddRow(Body, Toolbar, 0.f);

	// ---- 방 목록 카드 프레임
	UBorder* ListFrame = MakeCard(WidgetTree, TEXT("FindListFrame"), Paper, 24.f, 3.5f, FMargin(14.f, 14.f));
	USizeBox* ListHeight = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FindListHeight"));
	ListHeight->SetHeightOverride(330.f);
	ListFrame->SetContent(ListHeight);

	UOverlay* ListStack = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("FindListStack"));
	ListHeight->SetContent(ListStack);

	RoomListScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RoomListScroll"));
	RoomListScroll->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
	ListStack->AddChildToOverlay(RoomListScroll);

	// 빈 상태 / 검색 중 안내
	EmptyStateBox = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FindEmptyState"));
	EmptyStateBox->SetBrushColor(FLinearColor::Transparent);
	EmptyStateBox->SetHorizontalAlignment(HAlign_Center);
	EmptyStateBox->SetVerticalAlignment(VAlign_Center);

	UVerticalBox* EmptyCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FindEmptyCol"));
	EmptyHeadlineText = MakeCartoonText(WidgetTree, TEXT("EmptyHeadline"), LOCTEXT("EmptyHead", "열린 방이 없어요"), 24, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	EmptyDetailText = MakeCartoonText(WidgetTree, TEXT("EmptyDetail"), LOCTEXT("EmptyDetail", "새로고침하거나 직접 방을 만들어 보세요!"), 16, Muted, Navy, 0, TEXT("Regular"), 0.f);
	AddRow(EmptyCol, EmptyHeadlineText, 0.f, HAlign_Center);
	AddRow(EmptyCol, EmptyDetailText, 8.f, HAlign_Center);
	EmptyStateBox->SetContent(EmptyCol);
	UOverlaySlot* EmptySlot = ListStack->AddChildToOverlay(EmptyStateBox);
	EmptySlot->SetHorizontalAlignment(HAlign_Fill);
	EmptySlot->SetVerticalAlignment(VAlign_Fill);

	AddRow(Body, ListFrame, 14.f);

	// 상태 배너
	StatusBanner = MakeCard(WidgetTree, TEXT("FindStatusBanner"), SkySoft, 16.f, 2.5f, FMargin(16.f, 10.f));
	StatusText = MakeCartoonText(WidgetTree, TEXT("FindStatusText"), FText::GetEmpty(), 15, Navy, Navy, 0, TEXT("Bold"), 0.f);
	StatusBanner->SetContent(StatusText);
	StatusBanner->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Body, StatusBanner, 12.f);

	// 하단 버튼
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FindFooter"));
	USizeBox* CloseWrap = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FindCancelWrap"));
	CloseWrap->SetWidthOverride(160.f);
	CloseWrap->SetContent(MakePillButton(WidgetTree, TEXT("FindCancelButton"), LOCTEXT("Close", "닫기"), Paper, Navy, 20, 56.f, 0.f, Tmp, TEXT("Bold"), 18.f, 24.f, 5.f));
	CancelButton = Tmp;
	Footer->AddChildToHorizontalBox(CloseWrap);

	UHorizontalBoxSlot* JoinSlot = Footer->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("FindJoinButton"), LOCTEXT("Join", "선택한 방 참가하기"), Mint, Navy, 22, 56.f, 0.f, Tmp, TEXT("ExtraBold"), 22.f, 24.f, 5.f));
	JoinButton = Tmp;
	JoinSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	JoinSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));

	AddRow(Body, Footer, 16.f);
}

void UVTFindRoomWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (CloseButton)   { CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked); CloseButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (CancelButton)  { CancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked); CancelButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (RefreshButton) { RefreshButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRefreshClicked); RefreshButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (JoinButton)    { JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinClicked); JoinButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }

	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchesFound.AddUniqueDynamic(this, &ThisClass::HandleMatchesFound);
		Sessions->OnSessionFailed.AddUniqueDynamic(this, &ThisClass::HandleSessionFailed);
	}

	PrepareForOpen();
}

void UVTFindRoomWidget::NativeDestruct()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchesFound.RemoveAll(this);
		Sessions->OnSessionFailed.RemoveAll(this);
	}
	Super::NativeDestruct();
}

UVTSessionSubsystem* UVTFindRoomWidget::GetSessions() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UVTSessionSubsystem>() : nullptr;
}

void UVTFindRoomWidget::PrepareForOpen()
{
	const bool bSteam = GetSessions() && GetSessions()->IsUsingSteam();
	if (NetworkBadge)
	{
		NetworkBadge->SetBrush(PillBox(bSteam ? MintSoft : Cream, Navy, 2.5f));
	}
	if (NetworkBadgeText)
	{
		NetworkBadgeText->SetText(bSteam ? LOCTEXT("SteamMode", "Steam 서버") : LOCTEXT("LANMode", "LAN 네트워크"));
	}

	SelectedRow = INDEX_NONE;
	LastClickedRow = INDEX_NONE;
	SetStatus(FText::GetEmpty(), false);
	PopulateRooms(TArray<FVTMatchInfo>());
	HandleRefreshClicked();
}

void UVTFindRoomWidget::HandleRefreshClicked()
{
	if (bBusy)
	{
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	UVTSessionSubsystem* Sessions = GetSessions();
	if (!Sessions)
	{
		ShowEmptyState(LOCTEXT("NoService", "온라인 서비스를 찾을 수 없어요"), LOCTEXT("NoServiceSub", "잠시 후 다시 시도해 주세요"));
		SetStatus(LOCTEXT("NoSubsystem", "세션 시스템을 찾을 수 없습니다"), true);
		return;
	}

	SelectedRow = INDEX_NONE;
	CurrentMatches.Reset();
	RowButtons.Reset();
	RowProxies.Reset();
	if (RoomListScroll)
	{
		RoomListScroll->ClearChildren();
	}

	SetBusy(true, true);
	SetStatus(FText::GetEmpty(), false);
	ShowEmptyState(LOCTEXT("SearchingHead", "열린 방을 찾고 있어요..."), LOCTEXT("SearchingSub", "같은 버전의 자판기 타워 방만 모아옵니다"));
	if (CountBadgeText)
	{
		CountBadgeText->SetText(LOCTEXT("SearchingBadge", "검색 중..."));
	}
	Sessions->FindMatches();
}

void UVTFindRoomWidget::PopulateRooms(const TArray<FVTMatchInfo>& Matches)
{
	CurrentMatches = Matches;
	SelectedRow = INDEX_NONE;
	RowButtons.Reset();
	RowProxies.Reset();

	if (!RoomListScroll)
	{
		return;
	}
	RoomListScroll->ClearChildren();

	if (Matches.IsEmpty())
	{
		if (CountBadgeText)
		{
			CountBadgeText->SetText(LOCTEXT("ZeroRooms", "열린 방 0개"));
		}
		ShowEmptyState(LOCTEXT("EmptyHead", "열린 방이 없어요"), LOCTEXT("EmptyDetail", "새로고침하거나 직접 방을 만들어 보세요!"));
		RefreshSelectionVisuals();
		return;
	}

	if (EmptyStateBox)
	{
		EmptyStateBox->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CountBadgeText)
	{
		CountBadgeText->SetText(FText::Format(LOCTEXT("RoomCount", "열린 방 {0}개"), FText::AsNumber(Matches.Num())));
	}

	for (int32 i = 0; i < Matches.Num(); ++i)
	{
		const FVTMatchInfo& Match = Matches[i];
		const bool bFull = Match.MaxPlayers > 0 && Match.CurrentPlayers >= Match.MaxPlayers;
		const bool bJoinable = !bFull && !Match.bInProgress;

		UButton* RowBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *FString::Printf(TEXT("RoomRow_%d"), i));
		UVTRoomRowProxy* Proxy = NewObject<UVTRoomRowProxy>(this);
		Proxy->RowIndex = i;
		Proxy->Owner = this;
		RowBtn->OnClicked.AddDynamic(Proxy, &UVTRoomRowProxy::HandleClicked);
		RowProxies.Add(Proxy);

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("RoomRowContent_%d"), i));
		RowBtn->SetContent(Row);
		CastChecked<UButtonSlot>(Row->Slot)->SetHorizontalAlignment(HAlign_Fill);

		// 왼쪽: 상태 점 + 방 이름 / 방장
		const FLinearColor DotColor = bJoinable ? Mint : (Match.bInProgress ? Honey : Muted);
		UHorizontalBoxSlot* DotSlot = Row->AddChildToHorizontalBox(MakeDot(WidgetTree, *FString::Printf(TEXT("RoomDot_%d"), i), DotColor, 14.f));
		DotSlot->SetVerticalAlignment(VAlign_Center);
		DotSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));

		UVerticalBox* InfoCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *FString::Printf(TEXT("RoomInfo_%d"), i));
		const FString DisplayRoom = Match.RoomName.IsEmpty() ? FText::Format(NSLOCTEXT("VTSession", "RoomOf", "{0}의 방"), FText::FromString(Match.HostName)).ToString() : Match.RoomName;
		UTextBlock* TitleText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RoomTitle_%d"), i),
			FText::FromString(DisplayRoom), 20, bJoinable ? Navy : Muted, Navy, 0, TEXT("Bold"), 0.f);
		TitleText->SetJustification(ETextJustify::Left);

		UTextBlock* HostText = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("RoomHost_%d"), i),
			FText::Format(LOCTEXT("HostLine", "방장 · {0}"), FText::FromString(Match.HostName)),
			14, Muted, Navy, 0, TEXT("Regular"), 0.f);
		HostText->SetJustification(ETextJustify::Left);

		for (UTextBlock* Line : { TitleText, HostText })   // 긴 이름은 오른쪽 칩에 닿기 전에 ... 으로 줄인다
		{
			Line->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
			Line->SetClipping(EWidgetClipping::ClipToBounds);
		}
		InfoCol->AddChildToVerticalBox(TitleText)->SetHorizontalAlignment(HAlign_Fill);
		UVerticalBoxSlot* HostSlot = InfoCol->AddChildToVerticalBox(HostText);
		HostSlot->SetHorizontalAlignment(HAlign_Fill);
		HostSlot->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));

		UHorizontalBoxSlot* InfoSlot = Row->AddChildToHorizontalBox(InfoCol);
		InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		InfoSlot->SetVerticalAlignment(VAlign_Center);

		// 오른쪽 칩들: 인원 모드 / 맵 / 속도 / 상태 / 인원 / 핑
		UTextBlock* Dummy = nullptr;
		const FText ModeChipText = Match.MaxPlayers >= 3
			? LOCTEXT("ModeTrioChip", "1:1:1")
			: (Match.MaxPlayers == 1 ? LOCTEXT("ModeSoloChip", "연습") : LOCTEXT("ModeDuoChip", "1:1"));
		const FLinearColor ModeChipBg = Match.MaxPlayers >= 3 ? Mint : (Match.MaxPlayers == 1 ? SkySoft : CreamSoft);
		UBorder* ModeChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomMode_%d"), i), ModeChipText, ModeChipBg, Navy, 12, Dummy, FMargin(10.f, 4.f), 2.f);
		UHorizontalBoxSlot* ModeSlot = Row->AddChildToHorizontalBox(ModeChip);
		ModeSlot->SetVerticalAlignment(VAlign_Center);
		ModeSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		UBorder* MapChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomMap_%d"), i),
			UVTSessionSubsystem::GetArenaName(Match.ArenaIndex), SkySoft, Navy, 12, Dummy, FMargin(10.f, 4.f), 2.f);
		UHorizontalBoxSlot* MapSlot = Row->AddChildToHorizontalBox(MapChip);
		MapSlot->SetVerticalAlignment(VAlign_Center);
		MapSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		UBorder* SpeedChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomSpeed_%d"), i),
			Match.bQuickMatch ? LOCTEXT("QuickChip", "빠른 판") : LOCTEXT("NormalChip", "기본"),
			Match.bQuickMatch ? Honey : Cream, Navy, 12, Dummy, FMargin(10.f, 4.f), 2.f);
		UHorizontalBoxSlot* SpeedSlot = Row->AddChildToHorizontalBox(SpeedChip);
		SpeedSlot->SetVerticalAlignment(VAlign_Center);
		SpeedSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		const FText StateLabel = bFull
			? LOCTEXT("Full", "가득 참")
			: (Match.bInProgress ? LOCTEXT("Playing", "게임 중") : LOCTEXT("Waiting", "대기 중"));
		const FLinearColor StateBg = bJoinable ? MintSoft : (Match.bInProgress ? Cream : FLinearColor::FromSRGBColor(FColor(0xE8, 0xEB, 0xF0)));
		UBorder* StateChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomState_%d"), i), StateLabel, StateBg, Navy, 12, Dummy, FMargin(10.f, 4.f), 2.f);
		UHorizontalBoxSlot* StateSlot = Row->AddChildToHorizontalBox(StateChip);
		StateSlot->SetVerticalAlignment(VAlign_Center);
		StateSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		UBorder* CountChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomPlayers_%d"), i),
			FText::FromString(FString::Printf(TEXT("%d / %d"), Match.CurrentPlayers, FMath::Max(1, Match.MaxPlayers))),
			Paper, Navy, 13, Dummy, FMargin(11.f, 4.f), 2.f);
		UHorizontalBoxSlot* PlayerSlot = Row->AddChildToHorizontalBox(CountChip);
		PlayerSlot->SetVerticalAlignment(VAlign_Center);
		PlayerSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		const FLinearColor PingBg = Match.PingMs < 60 ? MintSoft : (Match.PingMs < 120 ? Cream : FLinearColor::FromSRGBColor(FColor(0xFF, 0xE3, 0xE0)));
		UBorder* PingChip = MakeBadge(WidgetTree, *FString::Printf(TEXT("RoomPing_%d"), i),
			FText::FromString(FString::Printf(TEXT("%dms"), FMath::Max(0, Match.PingMs))),
			PingBg, Navy, 12, Dummy, FMargin(10.f, 4.f), 2.f);
		UHorizontalBoxSlot* PingSlot = Row->AddChildToHorizontalBox(PingChip);
		PingSlot->SetVerticalAlignment(VAlign_Center);
		PingSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));

		UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(RoomListScroll->AddChild(RowBtn));
		if (ScrollSlot)
		{
			ScrollSlot->SetPadding(FMargin(4.f, 0.f, 4.f, 10.f));
		}
		RowButtons.Add(RowBtn);
	}

	// 첫 번째 입장 가능한 방을 자동 선택
	for (int32 i = 0; i < Matches.Num(); ++i)
	{
		if (IsRowJoinable(i))
		{
			SelectedRow = i;
			break;
		}
	}
	RefreshSelectionVisuals();
}

bool UVTFindRoomWidget::IsRowJoinable(int32 RowIndex) const
{
	if (!CurrentMatches.IsValidIndex(RowIndex))
	{
		return false;
	}
	const FVTMatchInfo& Match = CurrentMatches[RowIndex];
	const bool bFull = Match.MaxPlayers > 0 && Match.CurrentPlayers >= Match.MaxPlayers;
	return !bFull && !Match.bInProgress;
}

void UVTFindRoomWidget::SelectRow(int32 RowIndex)
{
	if (bBusy || !CurrentMatches.IsValidIndex(RowIndex))
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	const bool bDoubleClick = (LastClickedRow == RowIndex) && (Now - LastClickTime < 0.45);
	LastClickedRow = RowIndex;
	LastClickTime = Now;

	SelectedRow = RowIndex;
	RefreshSelectionVisuals();

	if (!IsRowJoinable(RowIndex))
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.55f);
		SetStatus(LOCTEXT("NotJoinable", "이미 가득 찼거나 게임이 진행 중인 방이에요"), true);
		return;
	}

	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.65f);
	SetStatus(FText::GetEmpty(), false);
	if (bDoubleClick)
	{
		HandleJoinClicked();
	}
}

void UVTFindRoomWidget::RefreshSelectionVisuals()
{
	for (int32 i = 0; i < RowButtons.Num(); ++i)
	{
		UButton* Btn = RowButtons[i];
		if (!Btn)
		{
			continue;
		}
		const bool bSelected = (i == SelectedRow);
		const bool bJoinable = IsRowJoinable(i);

		const FLinearColor Fill = bSelected ? SkySoft : (bJoinable ? FLinearColor::White : FLinearColor::FromSRGBColor(FColor(0xF3, 0xF4, 0xF8)));
		const FLinearColor OutlineColor = bSelected ? Sky : FLinearColor(Navy.R, Navy.G, Navy.B, bJoinable ? 0.55f : 0.25f);
		const float OutlineWidth = bSelected ? 4.f : 2.5f;

		FButtonStyle Style;
		Style.SetNormal(RoundedBox(Fill, 18.f, OutlineColor, OutlineWidth));
		Style.SetHovered(RoundedBox(bSelected ? SkySoft : CreamSoft, 18.f, bSelected ? Sky : Navy, bSelected ? 4.f : 3.f));
		Style.SetPressed(RoundedBox(Cream, 18.f, Navy, 3.5f));
		Style.SetDisabled(RoundedBox(FLinearColor::FromSRGBColor(FColor(0xEE, 0xF0, 0xF5)), 18.f, Muted, 2.f));
		Style.SetNormalPadding(FMargin(16.f, 12.f));
		Style.SetPressedPadding(FMargin(16.f, 14.f, 16.f, 10.f));
		Btn->SetStyle(Style);
	}

	if (JoinButton)
	{
		JoinButton->SetIsEnabled(!bBusy && IsRowJoinable(SelectedRow));
	}
}

void UVTFindRoomWidget::ShowEmptyState(const FText& Headline, const FText& Detail)
{
	if (EmptyHeadlineText) EmptyHeadlineText->SetText(Headline);
	if (EmptyDetailText)   EmptyDetailText->SetText(Detail);
	if (EmptyStateBox)     EmptyStateBox->SetVisibility(ESlateVisibility::Visible);
}

void UVTFindRoomWidget::SetStatus(const FText& Text, bool bIsError)
{
	if (!StatusBanner || !StatusText)
	{
		return;
	}
	if (Text.IsEmpty())
	{
		StatusBanner->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	StatusBanner->SetBrush(RoundedBox(
		bIsError ? FLinearColor::FromSRGBColor(FColor(0xFF, 0xE7, 0xE5)) : SkySoft,
		16.f,
		bIsError ? CoralDark : Navy,
		2.5f));
	StatusText->SetColorAndOpacity(FSlateColor(bIsError ? CoralDark : Navy));
	StatusText->SetText(Text);
	StatusBanner->SetVisibility(ESlateVisibility::Visible);
}

void UVTFindRoomWidget::SetBusy(bool bInBusy, bool bSearching)
{
	bBusy = bInBusy;
	if (CloseButton)   CloseButton->SetIsEnabled(!bBusy || bSearching);
	if (CancelButton)  CancelButton->SetIsEnabled(!bBusy || bSearching);
	if (RefreshButton) RefreshButton->SetIsEnabled(!bBusy);
	if (JoinButton)
	{
		JoinButton->SetIsEnabled(!bBusy && IsRowJoinable(SelectedRow));
		if (UTextBlock* Label = Cast<UTextBlock>(JoinButton->GetContent()))
		{
			Label->SetText((bBusy && !bSearching) ? LOCTEXT("JoiningBtn", "참가하는 중...") : LOCTEXT("Join", "선택한 방 참가하기"));
		}
	}
}

void UVTFindRoomWidget::CloseWindow()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.70f);
	RemoveFromParent();
	OnClosed.Broadcast();
}

void UVTFindRoomWidget::HandleButtonHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

FReply UVTFindRoomWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		CloseWindow();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UVTFindRoomWidget::HandleCloseClicked()
{
	CloseWindow();
}

void UVTFindRoomWidget::HandleJoinClicked()
{
	if (bBusy)
	{
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	UVTSessionSubsystem* Sessions = GetSessions();
	if (!Sessions || !IsRowJoinable(SelectedRow))
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.55f);
		SetStatus(LOCTEXT("PickJoinable", "참가할 수 있는 방을 선택해 주세요"), true);
		return;
	}

	SetBusy(true, false);
	SetStatus(LOCTEXT("Joining", "방에 들어가는 중..."), false);
	Sessions->JoinMatch(CurrentMatches[SelectedRow].Index);
}

void UVTFindRoomWidget::HandleMatchesFound(const TArray<FVTMatchInfo>& Matches)
{
	SetBusy(false, false);
	PopulateRooms(Matches);
	if (Matches.IsEmpty())
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.45f);
		SetStatus(LOCTEXT("NoneFound", "아직 열린 방이 없습니다"), false);
	}
	else
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_MatchFound"), 0.65f);
		SetStatus(FText::GetEmpty(), false);
	}
}

void UVTFindRoomWidget::HandleSessionFailed(const FString& Reason)
{
	SetBusy(false, false);
	VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.60f);
	SetStatus(FText::FromString(Reason), true);
	if (CurrentMatches.IsEmpty())
	{
		ShowEmptyState(LOCTEXT("SearchFailHead", "방을 불러오지 못했어요"), FText::FromString(Reason));
	}
	RefreshSelectionVisuals();
}

#undef LOCTEXT_NAMESPACE
