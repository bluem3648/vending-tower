#include "VTWidgetUtils.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"

UTextBlock* VTWidgetUtils::MakeText(UWidgetTree* Tree, const FName Name, const FText& Text, int32 Size, const FLinearColor& Color)
{
	UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	Block->SetText(Text);
	FSlateFontInfo Font = Block->GetFont();
	Font.Size = Size;
	Font.OutlineSettings.OutlineSize = 2;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.8f);
	Block->SetFont(Font);
	Block->SetColorAndOpacity(FSlateColor(Color));
	Block->SetJustification(ETextJustify::Center);
	return Block;
}

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/SlateTypes.h"

namespace VTCartoon
{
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

	FSlateRoundedBoxBrush Pill(const FLinearColor& Fill, float Outline)
	{
		return FSlateRoundedBoxBrush(Fill, 36.f, Navy, Outline);
	}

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
		Style.SetNormalPadding(FMargin(14.f, 0.f));
		Style.SetPressedPadding(FMargin(14.f, 4.f, 14.f, 0.f));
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

	void AddRow(UVerticalBox* Box, UWidget* Widget, float Top, EHorizontalAlignment Align)
	{
		UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Widget);
		Slot->SetHorizontalAlignment(Align);
		Slot->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
	}
}
