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
	// 왼쪽: 맵 사진, 오른쪽: 설정 한 줄씩, 아래: 버튼 하나
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("CreateModal"), 960.f,
		FText::GetEmpty(),
		LOCTEXT("Title", "방 만들기"),
		Coral, 0.f, true, 0.62f);

	WidgetTree->RootWidget = Shell.Root;
	CloseButton = Shell.CloseButton;

	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CreateColumns"));
	AddRow(Shell.Body, Columns, 4.f);
	Columns->AddChildToHorizontalBox(BuildMapPicker())->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* Form = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CreateForm"));
	UHorizontalBoxSlot* FormSlot = Columns->AddChildToHorizontalBox(Form);
	FormSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FormSlot->SetVerticalAlignment(VAlign_Center);
	FormSlot->SetPadding(FMargin(32.f, 0.f, 0.f, 0.f));

	auto AddLine = [this](UVerticalBox* Box, const TCHAR* Name, const FText& Title, UWidget* Control)
	{
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("%sLine"), Name));
		UTextBlock* Label = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("%sLabel"), Name), Title, 17, Navy, Navy, 0, TEXT("Bold"), 0.f);
		Label->SetJustification(ETextJustify::Left);
		USizeBox* LabelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%sLabelSize"), Name));
		LabelSize->SetWidthOverride(112.f);
		LabelSize->SetContent(Label);
		Line->AddChildToHorizontalBox(LabelSize)->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* ControlSlot = Line->AddChildToHorizontalBox(Control);
		ControlSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ControlSlot->SetVerticalAlignment(VAlign_Center);
		AddRow(Box, Line, Box->GetChildrenCount() ? 12.f : 0.f);
	};
	// 한 칸짜리 고르기: 고른 것만 색이 찬다
	using FChoice = TPair<const TCHAR*, FText>;
	auto MakeChoices = [this](const TCHAR* Name, std::initializer_list<FChoice> Choices, TArray<TObjectPtr<UButton>>& OutButtons)
	{
		UBorder* Frame = MakeCard(WidgetTree, *FString::Printf(TEXT("%sFrame"), Name), Paper, 16.f, 2.5f, FMargin(5.f));
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("%sRow"), Name));
		Frame->SetContent(Row);
		for (const FChoice& Choice : Choices)
		{
			UButton* Button = nullptr;
			Row->AddChildToHorizontalBox(MakePillButton(WidgetTree, Choice.Key, Choice.Value, Paper, Navy, 16, 36.f, 0.f, Button, TEXT("Bold"), 6.f, 12.f, 0.f))
				->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			OutButtons.Add(Button);
		}
		return Frame;
	};

	RoomNameInput = MakeInputBox(WidgetTree, TEXT("RoomNameInput"), LOCTEXT("RoomNameHint", "예: 한 판 붙자!"), 17, FMargin(14.f, 10.f));
	AddLine(Form, TEXT("Name"), LOCTEXT("RoomName", "방 이름"), RoomNameInput);

	TArray<TObjectPtr<UButton>> Buttons;
	AddLine(Form, TEXT("Mode"), LOCTEXT("Mode", "인원"), MakeChoices(TEXT("Mode"), {
		FChoice(TEXT("SoloButton"), LOCTEXT("Solo", "혼자")),
		FChoice(TEXT("DuoButton"), LOCTEXT("Duo", "1 : 1")),
		FChoice(TEXT("TrioButton"), LOCTEXT("Trio", "1 : 1 : 1")) }, Buttons));
	SoloButton = Buttons[0];
	DuoButton = Buttons[1];
	TrioButton = Buttons[2];

	// 혼자일 때만: 상대와 AI 난이도
	UVerticalBox* SoloBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SoloOptions"));
	UVerticalBox* LevelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LevelOptions"));
	AddLine(SoloBox, TEXT("Bot"), LOCTEXT("Opponent", "상대"), MakeChoices(TEXT("Bot"), {
		FChoice(TEXT("PracticeButton"), LOCTEXT("Practice", "연습")),
		FChoice(TEXT("OneBotButton"), LOCTEXT("OneBot", "AI 1명")),
		FChoice(TEXT("TwoBotsButton"), LOCTEXT("TwoBots", "AI 2명")) }, BotButtons));
	AddLine(LevelBox, TEXT("Level"), LOCTEXT("Level", "AI 난이도"), MakeChoices(TEXT("Level"), {
		FChoice(TEXT("EasyButton"), LOCTEXT("Easy", "쉬움")),
		FChoice(TEXT("MediumButton"), LOCTEXT("Medium", "보통")),
		FChoice(TEXT("HardButton"), LOCTEXT("Hard", "어려움")) }, LevelButtons));
	AddRow(SoloBox, LevelBox, 12.f);
	AddRow(Form, SoloBox, 12.f);
	SoloOptions = SoloBox;
	LevelOptions = LevelBox;

	Buttons.Reset();
	AddLine(Form, TEXT("Speed"), LOCTEXT("Speed", "경기 속도"), MakeChoices(TEXT("Speed"), {
		FChoice(TEXT("NormalSpeedButton"), LOCTEXT("Normal", "기본")),
		FChoice(TEXT("QuickSpeedButton"), LOCTEXT("Quick", "빠르게")) }, Buttons));
	NormalSpeedButton = Buttons[0];
	QuickSpeedButton = Buttons[1];
	SummaryTimeText = MakeCartoonText(WidgetTree, TEXT("SummaryTimeText"), FText::GetEmpty(), 14, Muted, Navy, 0, TEXT("Regular"), 0.f);
	AddRow(Form, SummaryTimeText, 7.f, HAlign_Right);

	// 상태 메시지 배너
	StatusBanner = MakeCard(WidgetTree, TEXT("CreateStatusBanner"), SkySoft, 16.f, 2.5f, FMargin(16.f, 10.f));
	StatusText = MakeCartoonText(WidgetTree, TEXT("CreateStatusText"), FText::GetEmpty(), 15, Navy, Navy, 0, TEXT("Bold"), 0.f);
	StatusBanner->SetContent(StatusText);
	StatusBanner->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(Shell.Body, StatusBanner, 16.f);

	UButton* Confirm = nullptr;
	AddRow(Shell.Body, MakePillButton(WidgetTree, TEXT("CreateConfirmButton"), LOCTEXT("Confirm", "방 만들기"), Coral, FLinearColor::White, 22, 56.f, 0.f, Confirm, TEXT("ExtraBold"), 22.f, 24.f, 5.f), 22.f);
	ConfirmButton = Confirm;
}

UWidget* UVTCreateRoomWidget::BuildMapPicker()
{
	// 사진 아래 ◀ 이름 ▶ : 맵이 늘어도 자리는 그대로다
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MapWidth"));
	Width->SetWidthOverride(340.f);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapColumn"));
	Width->SetContent(Column);

	USizeBox* PictureSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MapPictureSize"));
	PictureSize->SetHeightOverride(191.f);
	MapPicture = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MapPicture"));
	MapPicture->SetHorizontalAlignment(HAlign_Center);
	MapPicture->SetVerticalAlignment(VAlign_Center);
	MapQuestion = MakeCartoonText(WidgetTree, TEXT("MapQuestion"), FText::FromString(TEXT("?")), 72, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MapPicture->SetContent(MapQuestion);
	PictureSize->SetContent(MapPicture);
	AddRow(Column, PictureSize, 0.f);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MapRow"));
	auto AddArrow = [this, Row](const TCHAR* Name, const TCHAR* Glyph)
	{
		UButton* Button = nullptr;
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%s_Wrap"), Name));
		Size->SetWidthOverride(48.f);
		Size->SetContent(MakePillButton(WidgetTree, Name, FText::FromString(Glyph), Paper, Navy, 17, 44.f, 0.f, Button, TEXT("ExtraBold"), 4.f, 16.f, 3.f));
		Row->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
		return Button;
	};
	PrevMapButton = AddArrow(TEXT("PrevMapButton"), TEXT("\u25C0"));
	UVerticalBox* Texts = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapTexts"));
	MapNameText = MakeCartoonText(WidgetTree, TEXT("MapNameText"), FText::GetEmpty(), 21, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MapCountText = MakeCartoonText(WidgetTree, TEXT("MapCountText"), FText::GetEmpty(), 13, Muted, Navy, 0, TEXT("Regular"), 0.f);
	AddRow(Texts, MapNameText, 0.f);
	AddRow(Texts, MapCountText, 2.f);
	UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(Texts);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	NextMapButton = AddArrow(TEXT("NextMapButton"), TEXT("\u25B6"));
	AddRow(Column, Row, 12.f);
	return Width;
}

void UVTCreateRoomWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (CloseButton)       { CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked); CloseButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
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
	// 고른 것은 모두 같은 색. 색이 여러 가지면 눈이 어지럽다
	auto Pick = [](UButton* Button, bool bOn)
	{
		ApplyButtonColors(Button, bOn ? Sky : Paper, bOn ? FLinearColor::White : Navy, 12.f, 0.f);
		if (!Button) return;
		FButtonStyle Style = Button->GetStyle();
		for (FSlateBrush* Brush : { &Style.Normal, &Style.Hovered, &Style.Pressed, &Style.Disabled })
		{
			Brush->OutlineSettings.Color = Brush->TintColor;   // 테두리 색이 다르면 폭이 0 이어도 모서리에 비친다
		}
		Button->SetStyle(Style);
	};
	Pick(SoloButton, SelectedMaxPlayers == 1);
	Pick(DuoButton, SelectedMaxPlayers == 2);
	Pick(TrioButton, SelectedMaxPlayers == 3);
	Pick(NormalSpeedButton, !bQuickMatch);
	Pick(QuickSpeedButton, bQuickMatch);
	for (int32 Index = 0; Index < BotButtons.Num(); ++Index)   Pick(BotButtons[Index], Index == SelectedBots);
	for (int32 Index = 0; Index < LevelButtons.Num(); ++Index) Pick(LevelButtons[Index], Index == static_cast<int32>(SelectedLevel));

	if (SoloOptions)  SoloOptions->SetVisibility(SelectedMaxPlayers == 1 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (LevelOptions) LevelOptions->SetVisibility(SelectedBots > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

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
			Label->SetText(bBusy ? LOCTEXT("CreatingBtn", "방을 만드는 중...") : LOCTEXT("Confirm", "방 만들기"));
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
