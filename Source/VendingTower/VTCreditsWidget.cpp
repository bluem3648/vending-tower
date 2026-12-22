#include "VTCreditsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "VTAudio.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTCredits"

using namespace VTCartoon;

bool UVTCreditsWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	FModalShell Shell = BuildModalShell(WidgetTree, TEXT("Credits"), 760.f, LOCTEXT("Sub", "CREDITS"), LOCTEXT("Title", "만든 사람들"), Honey);
	WidgetTree->RootWidget = Shell.Root;
	CloseButton = Shell.CloseButton;
	Shell.CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClose);

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CreditsSize"));
	Size->SetHeightOverride(470.f);
	Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("CreditsScroll"));
	Scroll->OnUserScrolled.AddUniqueDynamic(this, &ThisClass::HandleScrolled);
	Size->SetContent(Scroll);
	AddRow(Shell.Body, Size, 0.f);

	const auto Line = [this](const FText& Text, int32 FontSize, const FLinearColor& Color, FName Face, float Top)
	{
		UTextBlock* Block = MakeCartoonText(WidgetTree, NAME_None, Text, FontSize, Color, Navy, 0, Face, 0.f);
		Block->SetAutoWrapText(true);
		Block->SetJustification(ETextJustify::Center);
		UScrollBoxSlot* LineSlot = Cast<UScrollBoxSlot>(Scroll->AddChild(Block));
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetPadding(FMargin(8.f, Top, 8.f, 0.f));
	};
	const auto Head = [&](const FText& Text) { Line(Text, 19, CoralDark, TEXT("ExtraBold"), 34.f); };
	const auto Name = [&](const FText& Text) { Line(Text, 24, Navy, TEXT("ExtraBold"), 8.f); };
	const auto Note = [&](const FText& Text) { Line(Text, 15, NavySoft, TEXT("Regular"), 6.f); };

	Line(INVTEXT("VENDING TOWER"), 40, Navy, TEXT("ExtraBold"), 6.f);
	Line(LOCTEXT("Team", "팀 장갑충격"), 20, NavySoft, TEXT("Bold"), 6.f);

	Head(LOCTEXT("RoleArt", "팀장 · 3D 아트"));
	Name(LOCTEXT("LeeYoungwoong", "이영웅"));
	Head(LOCTEXT("RoleNetwork", "서버 · UI"));
	Name(LOCTEXT("ParkJaehyun", "박재현"));
	Head(LOCTEXT("RoleGameplay", "캐릭터 · 탑 · 크레인"));
	Name(LOCTEXT("ChoiJeongwoo", "최정우"));

	Head(LOCTEXT("Models", "모델과 텍스처"));
	Note(INVTEXT("\"Train Ticket Gate\" by nheitzman (Fab)\nCC BY 4.0 · creativecommons.org/licenses/by/4.0"));
	Note(LOCTEXT("GateChanged", "개찰구로 쓰려고 모양, 크기, 텍스처를 고쳤습니다"));
	Note(LOCTEXT("PolyHaven", "바닥과 벽 텍스처: Poly Haven (CC0)"));
	Note(LOCTEXT("Meshy", "일부 모델 제작 도구: Meshy"));

	Head(LOCTEXT("Sounds", "소리 (freesound.org, CC0)"));
	Note(INVTEXT("sgossner · BennettFilmTeacher · ZusIsKing · NeoSpica · 7of9Designs · wjoojoo · Unstableuranium · SignatureSoundsOrg · xkeril · blaukreuz · newagesoup · Nox_Sound · AndersHolm · CAT-FOX_ALEX · giddster · qubodup · colinpoh · simgo"));

	Head(LOCTEXT("Font", "글꼴"));
	Note(LOCTEXT("Nanum", "나눔스퀘어 · 네이버"));

	Head(LOCTEXT("Engine", "엔진"));
	Note(INVTEXT("Vending Tower uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.\nUnreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved."));

	Line(LOCTEXT("Thanks", "플레이해 주셔서 고마워요!"), 24, CoralDark, TEXT("ExtraBold"), 44.f);
	Line(FText::GetEmpty(), 20, Navy, TEXT("Regular"), 10.f);

	SetIsFocusable(true);
	SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);
	return true;
}

void UVTCreditsWidget::PrepareForOpen()
{
	Age = 0.f;
	AutoOffset = 0.f;
	bAuto = true;
	Scroll->SetScrollOffset(0.f);
	CloseButton->SetKeyboardFocus();   // A 나 엔터로 바로 닫을 수 있다
}

void UVTCreditsWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	Age += DeltaSeconds;
	if (bAuto && Age > 2.f)
	{
		AutoOffset = FMath::Min(AutoOffset + 38.f * DeltaSeconds, Scroll->GetScrollOffsetOfEnd());
		Scroll->SetScrollOffset(AutoOffset);
	}
}

void UVTCreditsWidget::HandleScrolled(float Offset)
{
	bAuto = false;
}

FReply UVTCreditsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		HandleClose();
		return FReply::Handled();
	}
	const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
	const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
	if (bUp || bDown)
	{
		bAuto = false;
		Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + (bDown ? 90.f : -90.f), 0.f, Scroll->GetScrollOffsetOfEnd()));
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UVTCreditsWidget::HandleClose()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.7f);
	RemoveFromParent();
	OnClosed.Broadcast();
}

#undef LOCTEXT_NAMESPACE
