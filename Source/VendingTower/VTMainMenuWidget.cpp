#include "VTMainMenuWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Kismet/KismetSystemLibrary.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTMainMenu"

namespace
{
	// 말랑한 카툰 팔레트
	const FLinearColor Navy = FLinearColor::FromSRGBColor(FColor(0x28, 0x34, 0x5C));
	const FLinearColor Coral = FLinearColor::FromSRGBColor(FColor(0xFF, 0x6B, 0x5B));
	const FLinearColor Sky = FLinearColor::FromSRGBColor(FColor(0x6A, 0xA9, 0xFF));
	const FLinearColor Honey = FLinearColor::FromSRGBColor(FColor(0xFF, 0xB0, 0x20));
	const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(0x6F, 0xCF, 0x97));
	const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor(0xFF, 0xE9, 0xA8));

	UTextBlock* MakeCartoonText(UWidgetTree* Tree, const FName Name, const FText& Label, int32 Size, const FLinearColor& Color,
		const FLinearColor& Outline, int32 OutlineSize)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->SetText(Label);
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.TypefaceFontName = TEXT("Bold");
		Font.OutlineSettings.OutlineSize = OutlineSize;
		Font.OutlineSettings.OutlineColor = Outline;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetShadowOffset(FVector2D(0.f, OutlineSize > 0 ? 6.f : 0.f));
		Text->SetShadowColorAndOpacity(FLinearColor(Navy.R, Navy.G, Navy.B, 0.35f));
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}

	FSlateRoundedBoxBrush Pill(const FLinearColor& Fill, float Outline = 5.f)
	{
		return FSlateRoundedBoxBrush(Fill, 36.f, Navy, Outline);
	}

	/** 두꺼운 테두리 알약 버튼 + 아래쪽 그림자. Outer 를 화면에 넣고 Button 은 이벤트용 */
	UWidget* MakePillButton(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, float Height, float Angle, UButton*& OutButton)
	{
		USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_Size")));
		Size->SetHeightOverride(Height + 8.f);
		UOverlay* Overlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), *(Name.ToString() + TEXT("_Overlay")));
		Size->SetContent(Overlay);

		UBorder* Shadow = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(Name.ToString() + TEXT("_Shadow")));
		Shadow->SetBrush(Pill(Navy, 0.f));
		UOverlaySlot* ShadowSlot = Overlay->AddChildToOverlay(Shadow);
		ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
		ShadowSlot->SetVerticalAlignment(VAlign_Fill);
		ShadowSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));

		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		FButtonStyle Style;
		Style.SetNormal(Pill(Fill));
		Style.SetHovered(Pill(Fill * 1.08f + FLinearColor(0.04f, 0.04f, 0.04f, 0.f)));
		Style.SetPressed(Pill(Fill * 0.9f));
		Style.SetDisabled(Pill(FLinearColor(0.75f, 0.75f, 0.78f)));
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f, 4.f, 0.f, 0.f));
		Button->SetStyle(Style);
		Button->SetContent(MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Label")), Label, FontSize, TextColor, Navy, 0));
		UOverlaySlot* ButtonSlot = Overlay->AddChildToOverlay(Button);
		ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
		ButtonSlot->SetVerticalAlignment(VAlign_Fill);
		ButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));

		Size->SetRenderTransformAngle(Angle);
		OutButton = Button;
		return Size;
	}

	void AddRow(UVerticalBox* Box, UWidget* Widget, float Top = 16.f, EHorizontalAlignment Align = HAlign_Fill)
	{
		UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Widget);
		Slot->SetHorizontalAlignment(Align);
		Slot->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
	}
}

bool UVTMainMenuWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	// 메뉴는 키보드·게임패드 포커스를 받는다
	SetIsFocusable(true);
	return true;
}

void UVTMainMenuWidget::BuildDefaultLayout()
{
	// 배경은 비워 둔다: 뒤에 L_MainMenu 의 3D 장면(자판기 둘이 싸우는 모습)이 보인다
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// ---- 왼쪽: 제목 + 버튼
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Menu"));
	UCanvasPanelSlot* LeftSlot = Root->AddChildToCanvas(Left);
	LeftSlot->SetAnchors(FAnchors(0.f, 0.f));
	LeftSlot->SetPosition(FVector2D(110.f, 70.f));
	LeftSlot->SetAutoSize(true);

	UTextBlock* Sub = MakeCartoonText(WidgetTree, TEXT("SubTitle"), LOCTEXT("Sub", "VENDING TOWER"), 30, Coral, FLinearColor::White, 3);
	Sub->SetRenderTransformAngle(-2.f);
	AddRow(Left, Sub, 0.f, HAlign_Left);

	// 글자마다 기울이고 색을 달리한 출렁이는 제목
	const TCHAR* Lines[] = { TEXT("자판기"), TEXT("타워") };
	const FLinearColor Colors[] = { Coral, Navy, Sky, Navy, Honey };
	const float Angles[] = { -6.f, 4.f, -3.f, 3.f, -5.f };
	int32 LetterIndex = 0;
	for (int32 LineIndex = 0; LineIndex < 2; ++LineIndex)
	{
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("TitleLine%d"), LineIndex));
		const FString Word = Lines[LineIndex];
		for (int32 c = 0; c < Word.Len(); ++c, ++LetterIndex)
		{
			UTextBlock* Letter = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("TitleLetter%d"), LetterIndex),
				FText::FromString(Word.Mid(c, 1)), 120, Colors[LetterIndex % 5], FLinearColor::White, 9);
			Letter->SetRenderTransformPivot(FVector2D(0.5f, 0.7f));
			Letter->SetRenderTransformAngle(Angles[LetterIndex % 5]);
			UHorizontalBoxSlot* LetterSlot = Line->AddChildToHorizontalBox(Letter);
			LetterSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
			TitleLetters.Add(Letter);
			TitleBaseAngles.Add(Angles[LetterIndex % 5]);
		}
		AddRow(Left, Line, LineIndex == 0 ? 0.f : -26.f, HAlign_Left);
	}

	UVerticalBox* Buttons = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Buttons"));
	USizeBox* ButtonsSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ButtonsSize"));
	ButtonsSize->SetWidthOverride(380.f);
	ButtonsSize->SetContent(Buttons);
	AddRow(Left, ButtonsSize, 36.f, HAlign_Left);

	UButton* Tmp = nullptr;
	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("CreateButton"), LOCTEXT("Create", "방 만들기"), Coral, FLinearColor::White, 34, 76.f, -2.f, Tmp), 0.f);
	CreateButton = Tmp;
	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("FindButton"), LOCTEXT("Find", "방 찾기"), FLinearColor::White, Navy, 28, 64.f, 1.5f, Tmp));
	FindButton = Tmp;

	// 찾은 방 목록 (흰 카드)
	UBorder* ListCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MatchListCard"));
	ListCard->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 18.f, Navy, 4.f));
	ListCard->SetPadding(FMargin(10.f));
	MatchList = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("MatchList"));
	ListCard->SetContent(MatchList);
	AddRow(Buttons, ListCard, 18.f);

	UHorizontalBox* Bottom = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BottomRow"));
	UHorizontalBoxSlot* JoinSlot = Bottom->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("JoinButton"), LOCTEXT("Join", "참가"), Mint, Navy, 26, 58.f, -1.f, Tmp));
	JoinButton = Tmp;
	JoinSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UHorizontalBoxSlot* QuitSlot = Bottom->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("QuitButton"), LOCTEXT("Quit", "게임 종료"), Cream, Navy, 20, 50.f, 1.f, Tmp));
	QuitButton = Tmp;
	QuitSlot->SetPadding(FMargin(14.f, 4.f, 0.f, 0.f));
	QuitSlot->SetVerticalAlignment(VAlign_Center);
	AddRow(Buttons, Bottom, 18.f);

	// ---- 오른쪽 아래: 상태 알약
	UBorder* StatusPill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StatusPill"));
	StatusPill->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 20.f, Navy, 3.f));
	StatusPill->SetPadding(FMargin(18.f, 8.f));
	StatusText = MakeCartoonText(WidgetTree, TEXT("StatusText"), FText::GetEmpty(), 18, Navy, Navy, 0);
	StatusPill->SetContent(StatusText);
	UCanvasPanelSlot* StatusSlot = Root->AddChildToCanvas(StatusPill);
	StatusSlot->SetAnchors(FAnchors(1.f, 1.f));
	StatusSlot->SetAlignment(FVector2D(1.f, 1.f));
	StatusSlot->SetPosition(FVector2D(-32.f, -28.f));
	StatusSlot->SetAutoSize(true);
}

void UVTMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// 제목 글자가 말랑하게 출렁인다
	WobbleTime += InDeltaTime;
	for (int32 Index = 0; Index < TitleLetters.Num(); ++Index)
	{
		if (UTextBlock* Letter = TitleLetters[Index])
		{
			const float Phase = WobbleTime * 2.2f + Index * 0.9f;
			Letter->SetRenderTransformAngle(TitleBaseAngles[Index] + 3.f * FMath::Sin(Phase));
			Letter->SetRenderTranslation(FVector2D(0.f, 5.f * FMath::Sin(Phase * 0.8f)));
		}
	}
}

UVTSessionSubsystem* UVTMainMenuWidget::GetSessions() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UVTSessionSubsystem>() : nullptr;
}

void UVTMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (CreateButton) CreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCreateClicked);
	if (FindButton)   FindButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFindClicked);
	if (JoinButton)   JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinClicked);
	if (QuitButton)   QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked);
	if (JoinButton)   JoinButton->SetIsEnabled(false);

	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchesFound.AddUniqueDynamic(this, &ThisClass::HandleMatchesFound);
		Sessions->OnSessionFailed.AddUniqueDynamic(this, &ThisClass::HandleSessionFailed);
		SetStatus(Sessions->IsUsingSteam()
			? LOCTEXT("Steam", "Steam 연결됨")
			: LOCTEXT("NoSteam", "Steam 없음 — 같은 네트워크(LAN)로만 찾습니다"));
	}
}

void UVTMainMenuWidget::NativeDestruct()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnMatchesFound.RemoveAll(this);
		Sessions->OnSessionFailed.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UVTMainMenuWidget::SetStatus(const FText& Text)
{
	if (StatusText)
	{
		StatusText->SetText(Text);
	}
}

void UVTMainMenuWidget::SetBusy(bool bBusy)
{
	if (CreateButton) CreateButton->SetIsEnabled(!bBusy);
	if (FindButton)   FindButton->SetIsEnabled(!bBusy);
	if (JoinButton)   JoinButton->SetIsEnabled(!bBusy && MatchIndices.Num() > 0);
}

void UVTMainMenuWidget::HandleCreateClicked()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		SetBusy(true);
		SetStatus(LOCTEXT("Creating", "방을 만드는 중..."));
		Sessions->CreateMatch();
	}
}

void UVTMainMenuWidget::HandleFindClicked()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		SetBusy(true);
		SetStatus(LOCTEXT("Finding", "방을 찾는 중..."));
		Sessions->FindMatches();
	}
}

void UVTMainMenuWidget::HandleJoinClicked()
{
	UVTSessionSubsystem* Sessions = GetSessions();
	if (!Sessions || !MatchList)
	{
		return;
	}
	const int32 Row = MatchList->GetSelectedIndex();
	if (!MatchIndices.IsValidIndex(Row))
	{
		SetStatus(LOCTEXT("PickRoom", "참가할 방을 고르세요"));
		return;
	}
	SetBusy(true);
	SetStatus(LOCTEXT("Joining", "참가하는 중..."));
	Sessions->JoinMatch(MatchIndices[Row]);
}

void UVTMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UVTMainMenuWidget::HandleMatchesFound(const TArray<FVTMatchInfo>& Matches)
{
	MatchIndices.Reset();
	if (MatchList)
	{
		MatchList->ClearOptions();
		for (const FVTMatchInfo& Match : Matches)
		{
			MatchList->AddOption(FString::Printf(TEXT("%s  (%d/%d, %dms)"), *Match.HostName, Match.CurrentPlayers, Match.MaxPlayers, Match.PingMs));
			MatchIndices.Add(Match.Index);
		}
		if (MatchIndices.Num() > 0)
		{
			MatchList->SetSelectedIndex(0);
		}
	}

	SetBusy(false);
	SetStatus(Matches.Num() > 0
		? FText::Format(LOCTEXT("Found", "방 {0}개를 찾았습니다"), FText::AsNumber(Matches.Num()))
		: LOCTEXT("NoneFound", "열린 방이 없습니다"));
}

void UVTMainMenuWidget::HandleSessionFailed(const FString& Reason)
{
	SetBusy(false);
	SetStatus(FText::FromString(Reason));
}

#undef LOCTEXT_NAMESPACE
