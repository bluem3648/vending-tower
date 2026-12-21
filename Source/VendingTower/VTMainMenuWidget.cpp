#include "VTMainMenuWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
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
	UButton* MakeButton(UWidgetTree* Tree, const FName Name, const FText& Label)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		UTextBlock* Text = VTWidgetUtils::MakeText(Tree, *(Name.ToString() + TEXT("_Label")), Label, 24, FLinearColor(0.05f, 0.05f, 0.05f));
		Text->SetShadowOffset(FVector2D::ZeroVector);
		FSlateFontInfo Font = Text->GetFont();
		Font.OutlineSettings.OutlineSize = 0;
		Text->SetFont(Font);
		Button->SetContent(Text);
		return Button;
	}

	void AddRow(UVerticalBox* Box, UWidget* Widget, float Top = 12.f)
	{
		UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Widget);
		Slot->SetHorizontalAlignment(HAlign_Fill);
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
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(FLinearColor(0.08f, 0.1f, 0.14f, 1.f));
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Menu"));
	Root->SetContent(Box);

	AddRow(Box, VTWidgetUtils::MakeText(WidgetTree, TEXT("Title"), LOCTEXT("Title", "자판기 타워"), 64, FLinearColor(1.f, 0.85f, 0.2f)), 0.f);
	CreateButton = MakeButton(WidgetTree, TEXT("CreateButton"), LOCTEXT("Create", "방 만들기"));
	FindButton = MakeButton(WidgetTree, TEXT("FindButton"), LOCTEXT("Find", "방 찾기"));
	MatchList = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("MatchList"));
	JoinButton = MakeButton(WidgetTree, TEXT("JoinButton"), LOCTEXT("Join", "참가"));
	QuitButton = MakeButton(WidgetTree, TEXT("QuitButton"), LOCTEXT("Quit", "게임 종료"));
	StatusText = VTWidgetUtils::MakeText(WidgetTree, TEXT("StatusText"), FText::GetEmpty(), 18, FLinearColor(0.8f, 0.8f, 0.8f));

	AddRow(Box, CreateButton, 32.f);
	AddRow(Box, FindButton);
	AddRow(Box, MatchList);
	AddRow(Box, JoinButton);
	AddRow(Box, QuitButton, 32.f);
	AddRow(Box, StatusText, 24.f);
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
