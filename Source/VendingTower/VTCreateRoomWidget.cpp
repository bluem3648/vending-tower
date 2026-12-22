#include "VTCreateRoomWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "VTAudio.h"
#include "VTHUDWidget.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTCreateRoom"

using namespace VTCartoon;

bool UVTCreateRoomWidget::Initialize()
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

void UVTCreateRoomWidget::BuildDefaultLayout()
{
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("CreateModal"), 660.f,
		LOCTEXT("Sub", "CREATE ROOM"),
		LOCTEXT("Title", "방 만들기"),
		Coral, 0.f, true, 0.62f);

	WidgetTree->RootWidget = Shell.Root;
	CloseButton = Shell.CloseButton;
	UVerticalBox* Body = Shell.Body;

	// ---- 설정 카드
	UBorder* FormCard = MakeCard(WidgetTree, TEXT("CreateFormCard"), Paper, 24.f, 3.5f, FMargin(24.f, 20.f));
	UVerticalBox* Form = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CreateForm"));
	FormCard->SetContent(Form);
	AddRow(Body, FormCard, 0.f);

	// 방 이름 헤더 + 글자 수
	UHorizontalBox* NameHeader = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("NameHeader"));
	UTextBlock* NameLabel = MakeCartoonText(WidgetTree, TEXT("NameLabel"), LOCTEXT("RoomName", "방 이름"), 19, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	NameLabel->SetJustification(ETextJustify::Left);
	UHorizontalBoxSlot* NameLabelSlot = NameHeader->AddChildToHorizontalBox(NameLabel);
	NameLabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameLabelSlot->SetVerticalAlignment(VAlign_Center);

	CharCountText = MakeCartoonText(WidgetTree, TEXT("CharCountText"), FText::FromString(TEXT("0 / 24")), 14, Muted, Navy, 0, TEXT("Regular"), 0.f);
	CharCountText->SetJustification(ETextJustify::Right);
	UHorizontalBoxSlot* CountSlot = NameHeader->AddChildToHorizontalBox(CharCountText);
	CountSlot->SetVerticalAlignment(VAlign_Center);
	AddRow(Form, NameHeader, 0.f);

	RoomNameInput = MakeInputBox(WidgetTree, TEXT("RoomNameInput"), LOCTEXT("RoomNameHint", "예: 한 판 붙자!"), 20, FMargin(16.f, 12.f));
	AddRow(Form, RoomNameInput, 8.f);

	// 플레이 모드
	UTextBlock* ModeLabel = MakeCartoonText(WidgetTree, TEXT("ModeLabel"), LOCTEXT("Mode", "플레이 인원"), 19, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	ModeLabel->SetJustification(ETextJustify::Left);
	AddRow(Form, ModeLabel, 14.f, HAlign_Left);

	UHorizontalBox* ModeRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ModeRow"));
	UButton* Tmp = nullptr;
	UHorizontalBoxSlot* SoloSlot = ModeRow->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("SoloButton"), LOCTEXT("Solo", "혼자 (1명)"), Paper, Navy, 17, 52.f, 0.f, Tmp, TEXT("Bold"), 14.f, 18.f, 4.f));
	SoloButton = Tmp;
	SoloSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UHorizontalBoxSlot* DuoSlot = ModeRow->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("DuoButton"), LOCTEXT("Duo", "1 : 1 (2명)"), Coral, FLinearColor::White, 17, 52.f, 0.f, Tmp, TEXT("Bold"), 14.f, 18.f, 4.f));
	DuoButton = Tmp;
	DuoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DuoSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));

	UHorizontalBoxSlot* TrioSlot = ModeRow->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("TrioButton"), LOCTEXT("Trio", "1:1:1 (3명)"), Paper, Navy, 17, 52.f, 0.f, Tmp, TEXT("Bold"), 14.f, 18.f, 4.f));
	TrioButton = Tmp;
	TrioSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TrioSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));
	AddRow(Form, ModeRow, 8.f);

	// 혼자: 상대와 AI 난이도
	UVerticalBox* SoloBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SoloOptions"));
	UVerticalBox* LevelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LevelOptions"));
	auto AddChoices = [this, &Tmp](UVerticalBox* Box, const TCHAR* Name, const FText& Title,
		std::initializer_list<TPair<const TCHAR*, FText>> Choices, TArray<TObjectPtr<UButton>>& OutButtons)
	{
		UTextBlock* Label = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("%sLabel"), Name), Title, 19, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
		Label->SetJustification(ETextJustify::Left);
		AddRow(Box, Label, 14.f, HAlign_Left);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("%sRow"), Name));
		for (const TPair<const TCHAR*, FText>& Choice : Choices)
		{
			UHorizontalBoxSlot* ChoiceSlot = Row->AddChildToHorizontalBox(
				MakePillButton(WidgetTree, Choice.Key, Choice.Value, Paper, Navy, 17, 46.f, 0.f, Tmp, TEXT("Bold"), 14.f, 18.f, 4.f));
			ChoiceSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ChoiceSlot->SetPadding(FMargin(OutButtons.Num() ? 10.f : 0.f, 0.f, 0.f, 0.f));
			OutButtons.Add(Tmp);
		}
		AddRow(Box, Row, 8.f);
	};
	using FChoice = TPair<const TCHAR*, FText>;
	AddChoices(SoloBox, TEXT("Bot"), LOCTEXT("Opponent", "상대"), {
		FChoice(TEXT("PracticeButton"), LOCTEXT("Practice", "없음 (연습)")),
		FChoice(TEXT("OneBotButton"), LOCTEXT("OneBot", "AI 1명")),
		FChoice(TEXT("TwoBotsButton"), LOCTEXT("TwoBots", "AI 2명")) }, BotButtons);
	AddChoices(LevelBox, TEXT("Level"), LOCTEXT("Level", "AI 난이도"), {
		FChoice(TEXT("EasyButton"), LOCTEXT("Easy", "쉬움")),
		FChoice(TEXT("MediumButton"), LOCTEXT("Medium", "보통")),
		FChoice(TEXT("HardButton"), LOCTEXT("Hard", "어려움")) }, LevelButtons);
	AddRow(SoloBox, LevelBox, 0.f);
	AddRow(Form, SoloBox, 0.f);
	SoloOptions = SoloBox;
	LevelOptions = LevelBox;

	// 맵
	UTextBlock* MapLabel = MakeCartoonText(WidgetTree, TEXT("MapLabel"), LOCTEXT("Map", "맵"), 19, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MapLabel->SetJustification(ETextJustify::Left);
	AddRow(Form, MapLabel, 14.f, HAlign_Left);
	AddRow(Form, BuildMapPicker(), 8.f);

	// 경기 시간
	UTextBlock* SpeedLabel = MakeCartoonText(WidgetTree, TEXT("SpeedLabel"), LOCTEXT("Speed", "경기 속도"), 19, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	SpeedLabel->SetJustification(ETextJustify::Left);
	AddRow(Form, SpeedLabel, 14.f, HAlign_Left);

	UHorizontalBox* SpeedRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SpeedRow"));
	UHorizontalBoxSlot* NormalSlot = SpeedRow->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("NormalSpeedButton"), LOCTEXT("Normal", "기본 한 판"), Honey, Navy, 18, 52.f, 0.f, Tmp, TEXT("Bold"), 18.f, 18.f, 4.f));
	NormalSpeedButton = Tmp;
	NormalSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UHorizontalBoxSlot* QuickSlot = SpeedRow->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("QuickSpeedButton"), LOCTEXT("Quick", "빠른 한 판"), Paper, Navy, 18, 52.f, 0.f, Tmp, TEXT("Bold"), 18.f, 18.f, 4.f));
	QuickSpeedButton = Tmp;
	QuickSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	QuickSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	AddRow(Form, SpeedRow, 8.f);

	// 요약 칩 바
	UBorder* SummaryCard = MakeCard(WidgetTree, TEXT("CreateSummaryCard"), Cream, 18.f, 2.5f, FMargin(16.f, 10.f));
	UHorizontalBox* SummaryRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SummaryRow"));
	SummaryCard->SetContent(SummaryRow);

	UTextBlock* NetTxt = nullptr;
	NetworkBadge = MakeBadge(WidgetTree, TEXT("CreateNetBadge"), LOCTEXT("LAN", "LAN"), Paper, Navy, 13, NetTxt, FMargin(11.f, 4.f), 2.f);
	NetworkBadgeText = NetTxt;
	UHorizontalBoxSlot* NetSlot = SummaryRow->AddChildToHorizontalBox(NetworkBadge);
	NetSlot->SetVerticalAlignment(VAlign_Center);

	UTextBlock* PlayersTxt = nullptr;
	UBorder* PlayersBadge = MakeBadge(WidgetTree, TEXT("SummaryPlayersBadge"), FText::GetEmpty(), Paper, Navy, 13, PlayersTxt, FMargin(11.f, 4.f), 2.f);
	SummaryPlayersText = PlayersTxt;
	UHorizontalBoxSlot* PlayersSlot = SummaryRow->AddChildToHorizontalBox(PlayersBadge);
	PlayersSlot->SetVerticalAlignment(VAlign_Center);
	PlayersSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	SummaryTimeText = MakeCartoonText(WidgetTree, TEXT("SummaryTimeText"), FText::GetEmpty(), 14, Navy, Navy, 0, TEXT("Regular"), 0.f);
	SummaryTimeText->SetJustification(ETextJustify::Right);
	UHorizontalBoxSlot* TimeSlot = SummaryRow->AddChildToHorizontalBox(SummaryTimeText);
	TimeSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TimeSlot->SetVerticalAlignment(VAlign_Center);
	TimeSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));

	AddRow(Form, SummaryCard, 14.f);
	SummaryBar = SummaryCard;

	// 상태 메시지 배너
	StatusBanner = MakeCard(WidgetTree, TEXT("CreateStatusBanner"), SkySoft, 16.f, 2.5f, FMargin(16.f, 10.f));
	StatusText = MakeCartoonText(WidgetTree, TEXT("CreateStatusText"), FText::GetEmpty(), 15, Navy, Navy, 0, TEXT("Bold"), 0.f);
	StatusBanner->SetContent(StatusText);
	StatusBanner->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Body, StatusBanner, 14.f);

	// 하단 버튼
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CreateFooter"));
	USizeBox* CancelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CancelWrap"));
	CancelSize->SetWidthOverride(160.f);
	CancelSize->SetContent(MakePillButton(WidgetTree, TEXT("CreateCancelButton"), LOCTEXT("Cancel", "취소"), Paper, Navy, 20, 56.f, 0.f, Tmp, TEXT("Bold"), 18.f, 24.f, 5.f));
	CancelButton = Tmp;
	Footer->AddChildToHorizontalBox(CancelSize);

	UHorizontalBoxSlot* ConfirmSlot = Footer->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("CreateConfirmButton"), LOCTEXT("Confirm", "방 만들고 들어가기"), Coral, FLinearColor::White, 22, 56.f, 0.f, Tmp, TEXT("ExtraBold"), 22.f, 24.f, 5.f));
	ConfirmButton = Tmp;
	ConfirmSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ConfirmSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));

	AddRow(Body, Footer, 14.f);
}

UWidget* UVTCreateRoomWidget::BuildMapPicker()
{
	// ◀ [사진 | 이름, 번호] ▶ : 맵이 늘어도 자리는 그대로다
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapRow"));
	auto AddArrow = [this, Row](const TCHAR* Name, const TCHAR* Glyph)
	{
		UButton* Button = nullptr;
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%s_Wrap"), Name));
		Size->SetWidthOverride(56.f);
		Size->SetContent(MakePillButton(WidgetTree, Name, FText::FromString(Glyph), Paper, Navy, 20, 56.f, 0.f, Button, TEXT("ExtraBold"), 6.f, 18.f, 4.f));
		Row->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
		return Button;
	};
	PrevMapButton = AddArrow(TEXT("PrevMapButton"), TEXT("\u25C0"));

	UBorder* Card = MakeCard(WidgetTree, TEXT("MapCard"), SkySoft, 18.f, 2.5f, FMargin(10.f, 8.f));
	UHorizontalBox* Inside = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapInside"));
	Card->SetContent(Inside);
	USizeBox* PictureSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MapPictureSize"));
	PictureSize->SetWidthOverride(142.f);
	PictureSize->SetHeightOverride(80.f);
	MapPicture = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MapPicture"));
	MapPicture->SetHorizontalAlignment(HAlign_Center);
	MapPicture->SetVerticalAlignment(VAlign_Center);
	MapQuestion = MakeCartoonText(WidgetTree, TEXT("MapQuestion"), FText::FromString(TEXT("?")), 44, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MapPicture->SetContent(MapQuestion);
	PictureSize->SetContent(MapPicture);
	Inside->AddChildToHorizontalBox(PictureSize);

	UVerticalBox* Texts = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapTexts"));
	MapNameText = MakeCartoonText(WidgetTree, TEXT("MapNameText"), FText::GetEmpty(), 21, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MapNameText->SetAutoWrapText(true);
	MapCountText = MakeCartoonText(WidgetTree, TEXT("MapCountText"), FText::GetEmpty(), 14, Muted, Navy, 0, TEXT("Regular"), 0.f);
	AddRow(Texts, MapNameText, 0.f);
	AddRow(Texts, MapCountText, 6.f);
	UHorizontalBoxSlot* TextSlot = Inside->AddChildToHorizontalBox(Texts);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(10.f, 0.f, 4.f, 0.f));

	UHorizontalBoxSlot* CardSlot = Row->AddChildToHorizontalBox(Card);
	CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	CardSlot->SetPadding(FMargin(10.f, 0.f));
	NextMapButton = AddArrow(TEXT("NextMapButton"), TEXT("\u25B6"));
	return Row;
}

void UVTCreateRoomWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (CloseButton)       { CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked); CloseButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (CancelButton)      { CancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked); CancelButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (ConfirmButton)     { ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCreateClicked); ConfirmButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (SoloButton)        { SoloButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSoloClicked); SoloButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (DuoButton)         { DuoButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleDuoClicked); DuoButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (TrioButton)        { TrioButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTrioClicked); TrioButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (NormalSpeedButton) { NormalSpeedButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleNormalSpeedClicked); NormalSpeedButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (QuickSpeedButton)  { QuickSpeedButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuickSpeedClicked); QuickSpeedButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (BotButtons.Num() == 3 && LevelButtons.Num() == 3)
	{
		BotButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePracticeClicked);
		BotButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleOneBotClicked);
		BotButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTwoBotsClicked);
		LevelButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleEasyClicked);
		LevelButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMediumClicked);
		LevelButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleHardClicked);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			BotButtons[Index]->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered);
			LevelButtons[Index]->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered);
		}
	}
	if (PrevMapButton)     { PrevMapButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePrevMapClicked); PrevMapButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (NextMapButton)     { NextMapButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleNextMapClicked); NextMapButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (RoomNameInput)
	{
		RoomNameInput->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleRoomNameChanged);
		RoomNameInput->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandleRoomNameCommitted);
	}

	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchCreated.AddUniqueDynamic(this, &ThisClass::HandleMatchCreated);
		Sessions->OnSessionFailed.AddUniqueDynamic(this, &ThisClass::HandleSessionFailed);
	}

	PrepareForOpen();
}

void UVTCreateRoomWidget::NativeDestruct()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchCreated.RemoveAll(this);
		Sessions->OnSessionFailed.RemoveAll(this);
	}
	Super::NativeDestruct();
}

UVTSessionSubsystem* UVTCreateRoomWidget::GetSessions() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UVTSessionSubsystem>() : nullptr;
}

void UVTCreateRoomWidget::PrepareForOpen()
{
	SetBusy(false);
	SetStatus(FText::GetEmpty(), false);

	if (RoomNameInput)
	{
		const FString DefaultName = GetSessions() ? GetSessions()->GetDefaultRoomName() : NSLOCTEXT("VTSession", "DefaultRoom", "자판기 타워 대결").ToString();
		RoomNameInput->SetText(FText::FromString(DefaultName));
		HandleRoomNameChanged(FText::FromString(DefaultName));
		RoomNameInput->SetKeyboardFocus();
	}

	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::RefreshOptionVisuals()
{
	ApplyButtonColors(SoloButton, SelectedMaxPlayers == 1 ? Sky : Paper, SelectedMaxPlayers == 1 ? FLinearColor::White : Navy, 18.f, 3.5f);
	ApplyButtonColors(DuoButton, SelectedMaxPlayers == 2 ? Coral : Paper, SelectedMaxPlayers == 2 ? FLinearColor::White : Navy, 18.f, 3.5f);
	ApplyButtonColors(TrioButton, SelectedMaxPlayers == 3 ? Mint : Paper, Navy, 18.f, 3.5f);

	const bool bSolo = SelectedMaxPlayers == 1;
	if (SoloOptions)  SoloOptions->SetVisibility(bSolo ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (LevelOptions) LevelOptions->SetVisibility(SelectedBots > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	for (int32 Index = 0; Index < BotButtons.Num(); ++Index)
	{
		const bool bOn = Index == SelectedBots;
		ApplyButtonColors(BotButtons[Index], bOn ? Sky : Paper, bOn ? FLinearColor::White : Navy, 18.f, 3.5f);
	}
	const FLinearColor LevelColors[] = { Mint, Honey, Coral };
	for (int32 Index = 0; Index < LevelButtons.Num(); ++Index)
	{
		const bool bOn = Index == static_cast<int32>(SelectedLevel);
		ApplyButtonColors(LevelButtons[Index], bOn ? LevelColors[Index] : Paper, bOn && Index == 2 ? FLinearColor::White : Navy, 18.f, 3.5f);
	}

	if (MapPicture && MapNameText && MapCountText)
	{
		const TArray<FVTArenaInfo>& Arenas = UVTSessionSubsystem::GetArenas();
		const bool bRandom = !Arenas.IsValidIndex(SelectedArena);
		UTexture2D* Picture = bRandom ? nullptr : UVTHUDWidget::LoadUITexture(Arenas[SelectedArena].Picture);
		FSlateBrush Brush = RoundedBox(Picture ? FLinearColor::White : Honey, 12.f, Navy, 2.5f);
		Brush.SetResourceObject(Picture);
		MapPicture->SetBrush(Brush);
		MapQuestion->SetVisibility(bRandom ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		MapNameText->SetText(bRandom ? LOCTEXT("RandomMap", "랜덤") : Arenas[SelectedArena].Name);
		MapCountText->SetText(bRandom ? LOCTEXT("RandomMapHint", "아무 맵이나 골라요")
			: FText::FromString(FString::Printf(TEXT("%d / %d"), SelectedArena + 1, Arenas.Num())));
	}

	ApplyButtonColors(NormalSpeedButton, !bQuickMatch ? Honey : Paper, Navy, 18.f, 3.5f);
	ApplyButtonColors(QuickSpeedButton, bQuickMatch ? Mint : Paper, Navy, 18.f, 3.5f);

	const bool bSteam = GetSessions() && GetSessions()->IsUsingSteam();
	if (NetworkBadge)
	{
		NetworkBadge->SetBrush(PillBox(bSteam ? MintSoft : Paper, Navy, 2.f));
	}
	if (NetworkBadgeText)
	{
		NetworkBadgeText->SetText(bSteam ? LOCTEXT("Steam", "Steam") : LOCTEXT("LAN", "LAN"));
	}
	if (SummaryPlayersText)
	{
		const FText SummaryText = SelectedMaxPlayers == 1
			? (SelectedBots == 0 ? LOCTEXT("SumSolo", "1명 연습") : FText::Format(LOCTEXT("SumBots", "나 vs AI {0}명"), FText::AsNumber(SelectedBots)))
			: (SelectedMaxPlayers == 3 ? LOCTEXT("SumTrio", "최대 3명 (1:1:1)") : LOCTEXT("SumDuo", "최대 2명"));
		SummaryPlayersText->SetText(SummaryText);
	}
	if (SummaryTimeText)
	{
		SummaryTimeText->SetText(bQuickMatch
			? LOCTEXT("SumQuick", "탐색 10초 · 쌓기 8초 · 싸움 1분")
			: LOCTEXT("SumNormal", "탐색 20초 · 쌓기 10초 · 싸움 3분"));
	}
}

void UVTCreateRoomWidget::SetStatus(const FText& Text, bool bIsError)
{
	if (!StatusBanner || !StatusText)
	{
		return;
	}
	if (SummaryBar)
	{
		SummaryBar->SetVisibility(Text.IsEmpty() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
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

void UVTCreateRoomWidget::SetBusy(bool bInBusy)
{
	bBusy = bInBusy;
	if (CloseButton)       CloseButton->SetIsEnabled(!bBusy);
	if (CancelButton)      CancelButton->SetIsEnabled(!bBusy);
	if (ConfirmButton)     ConfirmButton->SetIsEnabled(!bBusy);
	if (SoloButton)        SoloButton->SetIsEnabled(!bBusy);
	if (DuoButton)         DuoButton->SetIsEnabled(!bBusy);
	if (TrioButton)        TrioButton->SetIsEnabled(!bBusy);
	for (UButton* Button : BotButtons)   Button->SetIsEnabled(!bBusy);
	for (UButton* Button : LevelButtons) Button->SetIsEnabled(!bBusy);
	if (PrevMapButton)     PrevMapButton->SetIsEnabled(!bBusy);
	if (NextMapButton)     NextMapButton->SetIsEnabled(!bBusy);
	if (NormalSpeedButton) NormalSpeedButton->SetIsEnabled(!bBusy);
	if (QuickSpeedButton)  QuickSpeedButton->SetIsEnabled(!bBusy);
	if (RoomNameInput)     RoomNameInput->SetIsEnabled(!bBusy);

	if (ConfirmButton)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(ConfirmButton->GetContent()))
		{
			Label->SetText(bBusy ? LOCTEXT("CreatingBtn", "방을 만드는 중...") : LOCTEXT("Confirm", "방 만들고 들어가기"));
		}
	}
}

void UVTCreateRoomWidget::CloseWindow()
{
	if (bBusy)
	{
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.70f);
	RemoveFromParent();
	OnClosed.Broadcast();
}

void UVTCreateRoomWidget::HandleButtonHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

FReply UVTCreateRoomWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		CloseWindow();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UVTCreateRoomWidget::HandleCloseClicked()
{
	CloseWindow();
}

void UVTCreateRoomWidget::HandleTrioClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	SelectedMaxPlayers = 3;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::HandleDuoClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	SelectedMaxPlayers = 2;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::HandleSoloClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	SelectedMaxPlayers = 1;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::SelectBots(int32 Count)
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	SelectedBots = Count;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::SelectLevel(EVTBotLevel Level)
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	SelectedLevel = Level;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::StepArena(int32 Direction)
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	const int32 Choices = UVTSessionSubsystem::GetArenas().Num() + 1;   // 마지막 칸은 랜덤
	SelectedArena = (SelectedArena + Direction + Choices) % Choices;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::HandlePrevMapClicked()  { StepArena(-1); }
void UVTCreateRoomWidget::HandleNextMapClicked()  { StepArena(1); }
void UVTCreateRoomWidget::HandlePracticeClicked() { SelectBots(0); }
void UVTCreateRoomWidget::HandleOneBotClicked()   { SelectBots(1); }
void UVTCreateRoomWidget::HandleTwoBotsClicked()  { SelectBots(2); }
void UVTCreateRoomWidget::HandleEasyClicked()     { SelectLevel(EVTBotLevel::Easy); }
void UVTCreateRoomWidget::HandleMediumClicked()   { SelectLevel(EVTBotLevel::Normal); }
void UVTCreateRoomWidget::HandleHardClicked()     { SelectLevel(EVTBotLevel::Hard); }

void UVTCreateRoomWidget::HandleNormalSpeedClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	bQuickMatch = false;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::HandleQuickSpeedClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
	bQuickMatch = true;
	RefreshOptionVisuals();
}

void UVTCreateRoomWidget::HandleRoomNameChanged(const FText& NewText)
{
	FString Str = NewText.ToString();
	if (Str.Len() > MaxRoomNameLength)
	{
		Str = Str.Left(MaxRoomNameLength);
		if (RoomNameInput)
		{
			RoomNameInput->SetText(FText::FromString(Str));
		}
	}
	if (CharCountText)
	{
		CharCountText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Str.Len(), MaxRoomNameLength)));
	}
}

void UVTCreateRoomWidget::HandleRoomNameCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (CommitMethod == ETextCommit::OnEnter && !bBusy)
	{
		HandleCreateClicked();
	}
}

void UVTCreateRoomWidget::HandleCreateClicked()
{
	if (bBusy)
	{
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	UVTSessionSubsystem* Sessions = GetSessions();
	if (!Sessions)
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.60f);
		SetStatus(LOCTEXT("NoSubsystem", "세션 시스템을 찾을 수 없습니다"), true);
		return;
	}

	FVTRoomCreateOptions Options;
	Options.RoomName = RoomNameInput ? RoomNameInput->GetText().ToString() : FString();
	Options.MaxPlayers = SelectedMaxPlayers;
	Options.bSoloPractice = (SelectedMaxPlayers == 1);
	Options.BotCount = SelectedMaxPlayers == 1 ? SelectedBots : 0;
	Options.BotLevel = SelectedLevel;
	Options.bQuickMatch = bQuickMatch;
	const int32 ArenaCount = UVTSessionSubsystem::GetArenas().Num();
	Options.ArenaIndex = SelectedArena < ArenaCount ? SelectedArena : FMath::RandRange(0, ArenaCount - 1);

	SetBusy(true);
	SetStatus(LOCTEXT("Creating", "방을 열고 대기실로 이동하는 중..."), false);
	Sessions->CreateMatchWithOptions(Options);
}

void UVTCreateRoomWidget::HandleMatchCreated()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_MatchFound"), 0.70f);
	SetStatus(LOCTEXT("Created", "방 생성 완료! 대기실로 들어갑니다"), false);
}

void UVTCreateRoomWidget::HandleSessionFailed(const FString& Reason)
{
	SetBusy(false);
	VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.60f);
	SetStatus(FText::FromString(Reason), true);
}

#undef LOCTEXT_NAMESPACE
