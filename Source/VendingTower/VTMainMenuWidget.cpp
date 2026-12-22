#include "VTMainMenuWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Kismet/KismetSystemLibrary.h"
#include "VTAudio.h"
#include "VTCreateRoomWidget.h"
#include "VTCreditsWidget.h"
#include "VTFindRoomWidget.h"
#include "VTPauseMenuWidget.h"
#include "VTSessionSubsystem.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTMainMenu"

using namespace VTCartoon;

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
	SetIsFocusable(true);
	return true;
}

void UVTMainMenuWidget::BuildDefaultLayout()
{
	// 배경은 비워 둔다: 뒤에 L_MainMenu 의 3D 장면(자판기 둘이 싸우는 모습)이 보인다
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// ---- 왼쪽: 타이틀 + 깔끔한 버튼 그룹
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Menu"));
	UCanvasPanelSlot* LeftSlot = Root->AddChildToCanvas(Left);
	LeftSlot->SetAnchors(FAnchors(0.f, 0.5f));
	LeftSlot->SetAlignment(FVector2D(0.f, 0.5f));
	LeftSlot->SetPosition(FVector2D(92.f, 12.f));
	LeftSlot->SetAutoSize(true);

	// 글자마다 기울이고 색을 달리한 출렁이는 NanumSquare ExtraBold 제목
	const TCHAR* Lines[] = { TEXT("Vending"), TEXT("Tower") };
	const FLinearColor Colors[] = { Coral, Navy, Sky, Navy, Honey, Coral, Navy, Sky, Navy, Honey, Coral, Navy };
	const float Angles[] = { -4.f, 2.5f, -2.f, 3.f, -3.f, 2.f, -2.5f, -3.5f, 2.5f, -2.f, 3.f, -3.f };
	int32 LetterIndex = 0;
	for (int32 LineIndex = 0; LineIndex < 2; ++LineIndex)
	{
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("TitleLine%d"), LineIndex));
		const FString Word = Lines[LineIndex];
		for (int32 c = 0; c < Word.Len(); ++c, ++LetterIndex)
		{
			UTextBlock* Letter = MakeCartoonText(WidgetTree, *FString::Printf(TEXT("TitleLetter%d"), LetterIndex),
				FText::FromString(Word.Mid(c, 1)), 88, Colors[LetterIndex % UE_ARRAY_COUNT(Colors)], FLinearColor::White, 7, TEXT("ExtraBold"), 5.f);
			Letter->SetRenderTransformPivot(FVector2D(0.5f, 0.7f));
			Letter->SetRenderTransformAngle(Angles[LetterIndex % UE_ARRAY_COUNT(Angles)]);
			UHorizontalBoxSlot* LetterSlot = Line->AddChildToHorizontalBox(Letter);
			LetterSlot->SetPadding(FMargin(0.f, 0.f, 1.f, 0.f));
			TitleLetters.Add(Letter);
			TitleBaseAngles.Add(Angles[LetterIndex % UE_ARRAY_COUNT(Angles)]);
		}
		AddRow(Left, Line, LineIndex == 0 ? 0.f : -16.f, HAlign_Left);
	}

	// 버튼 묶음 (충분한 너비로 글자 잘림/넘침 방지)
	USizeBox* ButtonsSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ButtonsSize"));
	ButtonsSize->SetWidthOverride(360.f);
	UVerticalBox* Buttons = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Buttons"));
	ButtonsSize->SetContent(Buttons);
	AddRow(Left, ButtonsSize, 34.f, HAlign_Left);

	UButton* Tmp = nullptr;
	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("CreateButton"), LOCTEXT("Create", "방 만들기"), Coral, FLinearColor::White, 28, 66.f, -1.5f, Tmp, TEXT("ExtraBold"), 28.f, 30.f, 7.f), 0.f);
	CreateButton = Tmp;

	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("FindButton"), LOCTEXT("Find", "방 찾기"), Paper, Navy, 25, 60.f, 1.f, Tmp, TEXT("Bold"), 28.f, 28.f, 6.f), 16.f);
	FindButton = Tmp;

	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("TutorialButton"), LOCTEXT("Tutorial", "튜토리얼"), Mint, Navy, 22, 54.f, -0.5f, Tmp, TEXT("Bold"), 24.f, 26.f, 5.f), 16.f);
	TutorialButton = Tmp;

	UHorizontalBox* Extras = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ExtraRow"));
	UHorizontalBoxSlot* SettingsSlot = Extras->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("SettingsButton"), LOCTEXT("Settings", "설정"), Sky, FLinearColor::White, 19, 50.f, 0.f, Tmp, TEXT("Bold"), 20.f, 24.f, 5.f));
	SettingsButton = Tmp;
	SettingsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	UHorizontalBoxSlot* CreditsSlot = Extras->AddChildToHorizontalBox(
		MakePillButton(WidgetTree, TEXT("CreditsButton"), LOCTEXT("Credits", "크레딧"), Honey, Navy, 19, 50.f, 0.f, Tmp, TEXT("Bold"), 12.f, 24.f, 5.f));
	CreditsButton = Tmp;
	CreditsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	CreditsSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));
	AddRow(Buttons, Extras, 16.f);

	AddRow(Buttons, MakePillButton(WidgetTree, TEXT("QuitButton"), LOCTEXT("Quit", "게임 종료"), Cream, Navy, 19, 50.f, 0.f, Tmp, TEXT("Bold"), 20.f, 24.f, 5.f), 14.f);
	QuitButton = Tmp;

	// ---- 오른쪽 아래: 연결 상태 알약
	UBorder* StatusPill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StatusPill"));
	StatusPill->SetBrush(PillBox(FLinearColor(Paper.R, Paper.G, Paper.B, 0.96f), Navy, 3.f));
	StatusPill->SetPadding(FMargin(18.f, 10.f));
	UHorizontalBox* StatusRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StatusRow"));
	StatusPill->SetContent(StatusRow);

	UWidget* DotWrap = MakeDot(WidgetTree, TEXT("StatusDot"), Honey, 12.f);
	StatusDot = Cast<UBorder>(Cast<USizeBox>(DotWrap)->GetContent());
	UHorizontalBoxSlot* DotSlot = StatusRow->AddChildToHorizontalBox(DotWrap);
	DotSlot->SetVerticalAlignment(VAlign_Center);
	DotSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));

	StatusText = MakeCartoonText(WidgetTree, TEXT("StatusText"), FText::GetEmpty(), 16, Navy, Navy, 0, TEXT("Bold"), 0.f);
	StatusRow->AddChildToHorizontalBox(StatusText)->SetVerticalAlignment(VAlign_Center);

	UCanvasPanelSlot* StatusSlot = Root->AddChildToCanvas(StatusPill);
	StatusSlot->SetAnchors(FAnchors(1.f, 1.f));
	StatusSlot->SetAlignment(FVector2D(1.f, 1.f));
	StatusSlot->SetPosition(FVector2D(-28.f, -24.f));
	StatusSlot->SetAutoSize(true);

	// ---- 처음 켰을 때 한 번
	FModalShell Shell = BuildModalShell(WidgetTree, TEXT("FirstTime"), 540.f, LOCTEXT("FirstSub", "WELCOME"),
		LOCTEXT("FirstTitle", "처음이신가요?"), Mint, 0.f, false, 0.5f);
	FirstTimePanel = Shell.Root;
	AddRow(Shell.Body, MakeCartoonText(WidgetTree, TEXT("FirstTimeLine"), LOCTEXT("FirstLine", "3분이면 쌓기부터 싸우기까지 배울 수 있어요."), 18, NavySoft, Navy, 0, TEXT("Bold"), 0.f), 0.f, HAlign_Left);
	AddRow(Shell.Body, MakePillButton(WidgetTree, TEXT("FirstTimeYes"), LOCTEXT("FirstYes", "튜토리얼 하기"), Mint, Navy, 24, 60.f, 0.f, Tmp, TEXT("ExtraBold"), 24.f, 26.f, 6.f), 20.f);
	FirstTimeYes = Tmp;
	AddRow(Shell.Body, MakePillButton(WidgetTree, TEXT("FirstTimeNo"), LOCTEXT("FirstNo", "괜찮아요"), Paper, Navy, 20, 52.f, 0.f, Tmp, TEXT("Bold"), 24.f, 24.f, 5.f), 14.f);
	FirstTimeNo = Tmp;
	UCanvasPanelSlot* FirstSlot = Root->AddChildToCanvas(FirstTimePanel);
	FirstSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FirstSlot->SetOffsets(FMargin(0.f));
	FirstTimePanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UVTMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	WobbleTime += InDeltaTime;
	for (int32 Index = 0; Index < TitleLetters.Num(); ++Index)
	{
		if (UTextBlock* Letter = TitleLetters[Index])
		{
			const float Phase = WobbleTime * 2.1f + Index * 0.85f;
			Letter->SetRenderTransformAngle(TitleBaseAngles[Index] + 2.4f * FMath::Sin(Phase));
			Letter->SetRenderTranslation(FVector2D(0.f, 4.f * FMath::Sin(Phase * 0.8f)));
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

	if (CreateButton)   { CreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCreateClicked); CreateButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (FindButton)     { FindButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFindClicked); FindButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (SettingsButton) { SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked); SettingsButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (QuitButton)     { QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked); QuitButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }

	if (TutorialButton) { TutorialButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTutorialClicked); TutorialButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (CreditsButton)  { CreditsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCreditsClicked); CreditsButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (FirstTimeYes)   { FirstTimeYes->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTutorialClicked); FirstTimeYes->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (FirstTimeNo)    { FirstTimeNo->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleTutorialDeclined); FirstTimeNo->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (FirstTimePanel && !VTUserSettings::WasTutorialAsked())
	{
		FirstTimePanel->SetVisibility(ESlateVisibility::Visible);
		SetMenuActive(false);
	}

	VTUserSettings::ApplyAudio(this);

	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnSessionFailed.AddUniqueDynamic(this, &ThisClass::HandleSessionFailed);
		const bool bSteam = Sessions->IsUsingSteam();
		SetStatus(bSteam
			? LOCTEXT("Steam", "Steam 연결됨")
			: LOCTEXT("NoSteam", "LAN 모드 — 같은 네트워크에서 방을 찾습니다"), bSteam);
		if (const FString Notice = Sessions->TakeNotice(); !Notice.IsEmpty())
		{
			HandleSessionFailed(Notice);
		}
	}
}

void UVTMainMenuWidget::HandleSessionFailed(const FString& Reason)
{
	SetStatus(FText::FromString(Reason), false);
}

void UVTMainMenuWidget::NativeDestruct()
{
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->OnSessionFailed.RemoveAll(this);
	}
	if (CreateRoomWindow) CreateRoomWindow->RemoveFromParent();
	if (FindRoomWindow)   FindRoomWindow->RemoveFromParent();
	if (SettingsMenu)     SettingsMenu->RemoveFromParent();
	if (CreditsWindow)    CreditsWindow->RemoveFromParent();
	Super::NativeDestruct();
}

void UVTMainMenuWidget::SetStatus(const FText& Text, bool bOnline)
{
	if (StatusText)
	{
		StatusText->SetText(Text);
	}
	if (StatusDot)
	{
		StatusDot->SetBrush(RoundedBox(bOnline ? Mint : Honey, 6.f, Navy, 2.f));
	}
}

void UVTMainMenuWidget::HandleButtonHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

void UVTMainMenuWidget::HandleCreateClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	if (FindRoomWindow && FindRoomWindow->IsInViewport())
	{
		FindRoomWindow->RemoveFromParent();
	}
	if (!CreateRoomWindow)
	{
		CreateRoomWindow = CreateWidget<UVTCreateRoomWidget>(GetOwningPlayer(), UVTCreateRoomWidget::StaticClass());
		if (!CreateRoomWindow)
		{
			return;
		}
		CreateRoomWindow->OnClosed.AddUObject(this, &ThisClass::HandleModalClosed);
	}
	SetMenuActive(false);
	CreateRoomWindow->AddToViewport(30);
	CreateRoomWindow->PrepareForOpen();
}

void UVTMainMenuWidget::HandleFindClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	if (CreateRoomWindow && CreateRoomWindow->IsInViewport())
	{
		CreateRoomWindow->RemoveFromParent();
	}
	if (!FindRoomWindow)
	{
		FindRoomWindow = CreateWidget<UVTFindRoomWidget>(GetOwningPlayer(), UVTFindRoomWidget::StaticClass());
		if (!FindRoomWindow)
		{
			return;
		}
		FindRoomWindow->OnClosed.AddUObject(this, &ThisClass::HandleModalClosed);
	}
	SetMenuActive(false);
	FindRoomWindow->AddToViewport(30);
	FindRoomWindow->PrepareForOpen();
	FindRoomWindow->SetKeyboardFocus();
}

void UVTMainMenuWidget::HandleSettingsClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseOpen"), 0.72f);
	if (!SettingsMenu)
	{
		SettingsMenu = CreateWidget<UVTPauseMenuWidget>(GetOwningPlayer(), UVTPauseMenuWidget::StaticClass());
		if (!SettingsMenu)
		{
			return;
		}
		SettingsMenu->OnClosed.AddUObject(this, &ThisClass::HandleModalClosed);
	}
	SettingsMenu->SetSettingsOnly(true);
	SetMenuActive(false);
	SettingsMenu->AddToViewport(40);
	SettingsMenu->SetKeyboardFocus();
}

void UVTMainMenuWidget::HandleTutorialClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	VTUserSettings::SetTutorialAsked();
	if (UVTSessionSubsystem* Sessions = GetSessions())
	{
		Sessions->StartTutorial();
	}
}

void UVTMainMenuWidget::HandleTutorialDeclined()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	VTUserSettings::SetTutorialAsked();
	FirstTimePanel->SetVisibility(ESlateVisibility::Collapsed);
	SetMenuActive(true);
	SetKeyboardFocus();
}

void UVTMainMenuWidget::HandleQuitClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.78f);
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UVTMainMenuWidget::HandleCreditsClicked()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseOpen"), 0.72f);
	if (!CreditsWindow)
	{
		CreditsWindow = CreateWidget<UVTCreditsWidget>(GetOwningPlayer(), UVTCreditsWidget::StaticClass());
		if (!CreditsWindow)
		{
			return;
		}
		CreditsWindow->OnClosed.AddUObject(this, &ThisClass::HandleModalClosed);
	}
	SetMenuActive(false);
	CreditsWindow->AddToViewport(40);
	CreditsWindow->PrepareForOpen();
}

void UVTMainMenuWidget::SetMenuActive(bool bActive)
{
	if (UWidget* Menu = WidgetTree ? WidgetTree->FindWidget(TEXT("Menu")) : nullptr)
	{
		Menu->SetVisibility(bActive ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
	}
}

void UVTMainMenuWidget::HandleModalClosed()
{
	SetMenuActive(true);
	SetKeyboardFocus();
}

#undef LOCTEXT_NAMESPACE
