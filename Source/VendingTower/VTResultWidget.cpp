#include "VTResultWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "VTGameState.h"
#include "VTPlayerState.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTResult"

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
	return true;
}

void UVTResultWidget::BuildDefaultLayout()
{
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
	Root->SetContent(Box);

	OutcomeText = VTWidgetUtils::MakeText(WidgetTree, TEXT("OutcomeText"), FText::GetEmpty(), 72);
	MyHeightText = VTWidgetUtils::MakeText(WidgetTree, TEXT("MyHeightText"), FText::GetEmpty(), 28);
	OpponentHeightText = VTWidgetUtils::MakeText(WidgetTree, TEXT("OpponentHeightText"), FText::GetEmpty(), 28, FLinearColor(0.8f, 0.8f, 0.8f));

	Box->AddChildToVerticalBox(OutcomeText)->SetHorizontalAlignment(HAlign_Center);
	Box->AddChildToVerticalBox(MyHeightText)->SetHorizontalAlignment(HAlign_Center);
	Box->AddChildToVerticalBox(OpponentHeightText)->SetHorizontalAlignment(HAlign_Center);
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

	FText Outcome;
	FLinearColor Color = FLinearColor::White;
	if (!GS->WinnerPlayerState)
	{
		Outcome = LOCTEXT("Draw", "무승부");
	}
	else if (GS->WinnerPlayerState == Mine)
	{
		Outcome = LOCTEXT("Win", "승리!");
		Color = FLinearColor(1.f, 0.85f, 0.2f);
	}
	else
	{
		Outcome = LOCTEXT("Lose", "패배");
		Color = FLinearColor(0.6f, 0.7f, 1.f);
	}

	FNumberFormattingOptions OneDecimal;
	OneDecimal.MinimumFractionalDigits = 1;
	OneDecimal.MaximumFractionalDigits = 1;
	auto Meters = [&OneDecimal](const AVTPlayerState* PS) { return FText::AsNumber(PS ? PS->TowerHeight / 100.f : 0.f, &OneDecimal); };

	if (OutcomeText)
	{
		OutcomeText->SetText(Outcome);
		OutcomeText->SetColorAndOpacity(FSlateColor(Color));
	}
	if (MyHeightText)
	{
		MyHeightText->SetText(FText::Format(LOCTEXT("Mine", "내 탑 {0} m"), Meters(MyPS)));
	}
	if (OpponentHeightText)
	{
		OpponentHeightText->SetText(OpponentPS
			? FText::Format(LOCTEXT("Opponent", "{0}의 탑 {1} m"), FText::FromString(OpponentPS->GetPlayerName()), Meters(OpponentPS))
			: LOCTEXT("OpponentLeft", "상대가 나갔습니다"));
	}
}

#undef LOCTEXT_NAMESPACE
