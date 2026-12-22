#include "VTWidgetUtils.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UObject/Package.h"
#include "VendingTower.h"

namespace
{
	TWeakObjectPtr<UFont> GNanumSquareFont;
	bool bExitCleanupBound = false;

	void CleanupNanumSquareFont()
	{
		if (UFont* Font = GNanumSquareFont.Get())
		{
			Font->RemoveFromRoot();
		}
		GNanumSquareFont.Reset();
	}

	FString ResolveNanumFontPath(const TCHAR* FileName)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("VendingTower/UI/Fonts") / FileName);
	}
}

#define LOCTEXT_NAMESPACE "VTKeys"

FText VTWidgetUtils::GetKeyName(const FKey& Key)
{
	if (Key == EKeys::LeftMouseButton) return LOCTEXT("LeftClick", "좌클릭");
	if (Key == EKeys::RightMouseButton) return LOCTEXT("RightClick", "우클릭");
	if (Key == EKeys::Gamepad_LeftX || Key == EKeys::Gamepad_LeftY || Key == EKeys::Gamepad_Left2D) return LOCTEXT("LeftStick", "왼쪽 스틱");
	if (Key == EKeys::Gamepad_RightX || Key == EKeys::Gamepad_RightY || Key == EKeys::Gamepad_Right2D) return LOCTEXT("RightStick", "오른쪽 스틱");
	static const TMap<FKey, const TCHAR*> Names = {
		{ EKeys::SpaceBar, TEXT("SPACE") }, { EKeys::LeftShift, TEXT("SHIFT") }, { EKeys::Escape, TEXT("ESC") },
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") },
		{ EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
		{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") },
		{ EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") } };
	const TCHAR* const* Found = Names.Find(Key);
	return Found ? FText::AsCultureInvariant(*Found) : Key.GetDisplayName(false);
}

#undef LOCTEXT_NAMESPACE

namespace VTWidgetUtils
{
	UFont* GetNanumSquareFont()
	{
		if (UFont* Existing = GNanumSquareFont.Get())
		{
			return Existing;
		}
		if (GExitPurge)
		{
			return nullptr;
		}

		const FString LightPath = ResolveNanumFontPath(TEXT("NanumSquareL.ttf"));
		const FString RegularPath = ResolveNanumFontPath(TEXT("NanumSquareR.ttf"));
		const FString BoldPath = ResolveNanumFontPath(TEXT("NanumSquareB.ttf"));
		const FString ExtraBoldPath = ResolveNanumFontPath(TEXT("NanumSquareEB.ttf"));

		UFont* Font = NewObject<UFont>(GetTransientPackage(), TEXT("VT_NanumSquareFont"), RF_Transient);
		Font->FontCacheType = EFontCacheType::Runtime;
		Font->RuntimeFontSource = ERuntimeFontSource::Asset;

		FCompositeFont& CompFont = Font->GetMutableInternalCompositeFont();
		auto TryAppend = [&CompFont](const FName TypefaceName, const FString& Path)
		{
			if (IFileManager::Get().FileExists(*Path))
			{
				CompFont.DefaultTypeface.AppendFont(TypefaceName, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			}
			else
			{
				UE_LOG(LogVendingTower, Warning, TEXT("[UI] 폰트 파일을 찾을 수 없습니다: %s"), *Path);
			}
		};

		TryAppend(TEXT("Light"), LightPath);
		TryAppend(TEXT("Regular"), RegularPath);
		TryAppend(TEXT("Bold"), BoldPath);
		TryAppend(TEXT("ExtraBold"), ExtraBoldPath);

		if (CompFont.DefaultTypeface.Fonts.IsEmpty())
		{
			return nullptr;
		}

		// NanumSquare 에 없는 기호는 엔진 기본 폰트로 자연스럽게 대체
		const TSharedRef<const FCompositeFont> DefaultCoreFont = FCoreStyle::GetDefaultFont();
		CompFont.FallbackTypeface.Typeface = DefaultCoreFont->DefaultTypeface;
		CompFont.FallbackTypeface.ScalingFactor = 1.f;

		Font->AddToRoot();
		GNanumSquareFont = Font;

		if (!bExitCleanupBound)
		{
			bExitCleanupBound = true;
			FCoreDelegates::OnPreExit.AddStatic(&CleanupNanumSquareFont);
		}
		return Font;
	}

	FSlateFontInfo MakeFont(int32 Size, FName Typeface, int32 OutlineSize, const FLinearColor& OutlineColor)
	{
		FSlateFontInfo FontInfo;
		if (UFont* Nanum = GetNanumSquareFont())
		{
			FontInfo = FSlateFontInfo(Nanum, Size, Typeface);
		}
		else
		{
			FontInfo = FCoreStyle::GetDefaultFontStyle(Typeface == TEXT("ExtraBold") ? TEXT("Bold") : Typeface, Size);
		}
		FontInfo.FontFallback = EFontFallback::FF_Max;
		FontInfo.OutlineSettings.OutlineSize = OutlineSize;
		FontInfo.OutlineSettings.OutlineColor = OutlineColor;
		return FontInfo;
	}

	UTextBlock* MakeText(UWidgetTree* Tree, const FName Name, const FText& Text, int32 Size,
		const FLinearColor& Color, FName Typeface)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Block->SetText(Text);
		Block->SetFont(MakeFont(Size, Typeface, 2, FLinearColor(0.10f, 0.14f, 0.25f, 0.85f)));
		Block->SetColorAndOpacity(FSlateColor(Color));
		Block->SetJustification(ETextJustify::Center);
		return Block;
	}
}

namespace VTCartoon
{
	const FLinearColor Navy       = FLinearColor::FromSRGBColor(FColor(0x28, 0x34, 0x5C));
	const FLinearColor NavySoft   = FLinearColor::FromSRGBColor(FColor(0x3E, 0x4E, 0x7E));
	const FLinearColor Coral      = FLinearColor::FromSRGBColor(FColor(0xFF, 0x6B, 0x5B));
	const FLinearColor CoralDark  = FLinearColor::FromSRGBColor(FColor(0xE0, 0x4D, 0x3E));
	const FLinearColor Sky        = FLinearColor::FromSRGBColor(FColor(0x55, 0x9C, 0xFF));
	const FLinearColor SkySoft    = FLinearColor::FromSRGBColor(FColor(0xE5, 0xF0, 0xFF));
	const FLinearColor Honey      = FLinearColor::FromSRGBColor(FColor(0xFF, 0xB8, 0x2E));
	const FLinearColor Mint       = FLinearColor::FromSRGBColor(FColor(0x5C, 0xC9, 0x8A));
	const FLinearColor MintSoft   = FLinearColor::FromSRGBColor(FColor(0xE4, 0xF9, 0xEC));
	const FLinearColor Cream      = FLinearColor::FromSRGBColor(FColor(0xFF, 0xEC, 0xB3));
	const FLinearColor CreamSoft  = FLinearColor::FromSRGBColor(FColor(0xFF, 0xF7, 0xDF));
	const FLinearColor Paper      = FLinearColor::FromSRGBColor(FColor(0xFF, 0xFD, 0xF7));
	const FLinearColor Muted      = FLinearColor::FromSRGBColor(FColor(0x69, 0x75, 0x96));
	const FLinearColor OverlayDim = FLinearColor(0.06f, 0.08f, 0.16f, 0.58f);

	UTextBlock* MakeCartoonText(UWidgetTree* Tree, const FName Name, const FText& Label, int32 Size,
		const FLinearColor& Color, const FLinearColor& Outline, int32 OutlineSize,
		FName Typeface, float ShadowOffsetY)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->SetText(Label);
		Text->SetFont(VTWidgetUtils::MakeFont(Size, Typeface, OutlineSize, Outline));
		Text->SetColorAndOpacity(FSlateColor(Color));

		const float EffectiveShadow = ShadowOffsetY >= 0.f ? ShadowOffsetY : (OutlineSize > 0 ? 5.f : 0.f);
		Text->SetShadowOffset(FVector2D(0.f, EffectiveShadow));
		Text->SetShadowColorAndOpacity(FLinearColor(Navy.R, Navy.G, Navy.B, 0.30f));
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}

	FSlateRoundedBoxBrush RoundedBox(const FLinearColor& Fill, float Radius,
		const FLinearColor& OutlineColor, float OutlineWidth)
	{
		return FSlateRoundedBoxBrush(Fill, Radius, OutlineColor, OutlineWidth);
	}

	FSlateRoundedBoxBrush PillBox(const FLinearColor& Fill, const FLinearColor& OutlineColor, float OutlineWidth)
	{
		return FSlateRoundedBoxBrush(Fill, OutlineColor, OutlineWidth);
	}

	FSlateRoundedBoxBrush Pill(const FLinearColor& Fill, float Outline)
	{
		return FSlateRoundedBoxBrush(Fill, Navy, Outline);
	}

	static FLinearColor LightenColor(const FLinearColor& C, float Mul, float Add)
	{
		return FLinearColor(
			FMath::Clamp(C.R * Mul + Add, 0.f, 1.f),
			FMath::Clamp(C.G * Mul + Add, 0.f, 1.f),
			FMath::Clamp(C.B * Mul + Add, 0.f, 1.f),
			C.A);
	}

	static FButtonStyle MakeStyledButtonStyle(const FLinearColor& Fill, float Radius, float Outline, float HorizontalPadding)
	{
		FButtonStyle Style;
		Style.SetNormal(RoundedBox(Fill, Radius, Navy, Outline));
		Style.SetHovered(RoundedBox(LightenColor(Fill, 1.05f, 0.05f), Radius, Navy, Outline));
		Style.SetPressed(RoundedBox(LightenColor(Fill, 0.92f, 0.f), Radius, Navy, Outline));
		Style.SetDisabled(RoundedBox(FLinearColor::FromSRGBColor(FColor(0xD8, 0xDC, 0xE6)), Radius,
			FLinearColor::FromSRGBColor(FColor(0x88, 0x92, 0xAB)), Outline));
		Style.SetNormalPadding(FMargin(HorizontalPadding, 0.f));
		Style.SetPressedPadding(FMargin(HorizontalPadding, 3.f, HorizontalPadding, 0.f));
		return Style;
	}

	UWidget* MakePillButton(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, float Height, float Angle, UButton*& OutButton,
		FName Typeface, float HorizontalPadding, float Radius, float ShadowOffset)
	{
		USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_Size")));
		Size->SetHeightOverride(Height + ShadowOffset);
		UOverlay* Overlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), *(Name.ToString() + TEXT("_Overlay")));
		Size->SetContent(Overlay);

		if (ShadowOffset > 0.f)
		{
			UBorder* Shadow = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(Name.ToString() + TEXT("_Shadow")));
			Shadow->SetBrush(RoundedBox(Navy, Radius, Navy, 0.f));
			UOverlaySlot* ShadowSlot = Overlay->AddChildToOverlay(Shadow);
			ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
			ShadowSlot->SetVerticalAlignment(VAlign_Fill);
			ShadowSlot->SetPadding(FMargin(0.f, ShadowOffset, 0.f, 0.f));
		}

		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Button->SetStyle(MakeStyledButtonStyle(Fill, Radius, 4.f, HorizontalPadding));
		UTextBlock* TextBlock = MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Label")), Label, FontSize, TextColor, Navy, 0, Typeface, 0.f);
		Button->SetContent(TextBlock);

		UOverlaySlot* ButtonSlot = Overlay->AddChildToOverlay(Button);
		ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
		ButtonSlot->SetVerticalAlignment(VAlign_Fill);
		ButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, ShadowOffset));

		if (!FMath::IsNearlyZero(Angle))
		{
			Size->SetRenderTransformAngle(Angle);
		}
		OutButton = Button;
		return Size;
	}

	void ApplyButtonColors(UButton* Button, const FLinearColor& Fill, const FLinearColor& TextColor,
		float Radius, float Outline)
	{
		if (!Button)
		{
			return;
		}
		Button->SetStyle(MakeStyledButtonStyle(Fill, Radius, Outline, 18.f));
		if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
		{
			Label->SetColorAndOpacity(FSlateColor(TextColor));
		}
	}

	UWidget* MakeCloseButton(UWidgetTree* Tree, const FName Name, UButton*& OutButton)
	{
		USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_Size")));
		Size->SetWidthOverride(44.f);
		Size->SetHeightOverride(48.f);

		UOverlay* Overlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), *(Name.ToString() + TEXT("_Overlay")));
		Size->SetContent(Overlay);

		UBorder* Shadow = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(Name.ToString() + TEXT("_Shadow")));
		Shadow->SetBrush(RoundedBox(Navy, 22.f, Navy, 0.f));
		UOverlaySlot* ShadowSlot = Overlay->AddChildToOverlay(Shadow);
		ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
		ShadowSlot->SetVerticalAlignment(VAlign_Fill);
		ShadowSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));

		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Button->SetStyle(MakeStyledButtonStyle(Paper, 22.f, 3.5f, 0.f));
		Button->SetContent(MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Label")), FText::FromString(TEXT("X")), 20, Navy, Navy, 0, TEXT("ExtraBold"), 0.f));

		UOverlaySlot* ButtonSlot = Overlay->AddChildToOverlay(Button);
		ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
		ButtonSlot->SetVerticalAlignment(VAlign_Fill);
		ButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

		OutButton = Button;
		return Size;
	}

	UBorder* MakeBadge(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, UTextBlock*& OutText, const FMargin& Padding, float Outline)
	{
		UBorder* Badge = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Badge->SetBrush(PillBox(Fill, Navy, Outline));
		Badge->SetPadding(Padding);
		OutText = MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Text")), Label, FontSize, TextColor, Navy, 0, TEXT("Bold"), 0.f);
		Badge->SetContent(OutText);
		return Badge;
	}

	UBorder* MakeCard(UWidgetTree* Tree, const FName Name, const FLinearColor& Fill,
		float Radius, float Outline, const FMargin& Padding, const FLinearColor& OutlineColor)
	{
		UBorder* Card = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Card->SetBrush(RoundedBox(Fill, Radius, OutlineColor, Outline));
		Card->SetPadding(Padding);
		return Card;
	}

	UEditableTextBox* MakeInputBox(UWidgetTree* Tree, const FName Name, const FText& Hint,
		int32 FontSize, const FMargin& Padding)
	{
		UEditableTextBox* Input = Tree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), Name);
		Input->SetHintText(Hint);

		FEditableTextBoxStyle Style;
		Style.SetBackgroundImageNormal(RoundedBox(Paper, 16.f, Navy, 3.5f));
		Style.SetBackgroundImageHovered(RoundedBox(FLinearColor::White, 16.f, Sky, 3.5f));
		Style.SetBackgroundImageFocused(RoundedBox(FLinearColor::White, 16.f, Coral, 4.f));
		Style.SetBackgroundImageReadOnly(RoundedBox(CreamSoft, 16.f, Muted, 3.f));
		Style.SetPadding(Padding);
		Style.SetFont(VTWidgetUtils::MakeFont(FontSize, TEXT("Regular")));
		Style.SetForegroundColor(FSlateColor(Navy));
		Style.SetFocusedForegroundColor(FSlateColor(Navy));
		Style.SetReadOnlyForegroundColor(FSlateColor(Muted));
		Input->WidgetStyle = Style;
		return Input;
	}

	FModalShell BuildModalShell(UWidgetTree* Tree, const FName Prefix, float Width,
		const FText& Subtitle, const FText& Title, const FLinearColor& AccentColor,
		float CardAngle, bool bIncludeCloseButton, float DimAlpha)
	{
		FModalShell Shell;
		const FString P = Prefix.ToString();

		Shell.Root = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), *(P + TEXT("_Root")));
		Shell.Root->SetAllNavigationRules(EUINavigationRule::Stop, NAME_None);   // 게임패드 선택이 창 밖으로 나가지 않게

		// 반투명 네이비 딤
		UBorder* Dim = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(P + TEXT("_Dim")));
		Dim->SetBrushColor(FLinearColor(OverlayDim.R, OverlayDim.G, OverlayDim.B, DimAlpha));
		UOverlaySlot* DimSlot = Shell.Root->AddChildToOverlay(Dim);
		DimSlot->SetHorizontalAlignment(HAlign_Fill);
		DimSlot->SetVerticalAlignment(VAlign_Fill);

		// 카드 + 하드 그림자 래퍼
		USizeBox* CardSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(P + TEXT("_CardSize")));
		CardSize->SetWidthOverride(Width);
		if (!FMath::IsNearlyZero(CardAngle))
		{
			CardSize->SetRenderTransformAngle(CardAngle);
		}
		UOverlaySlot* CardSlot = Shell.Root->AddChildToOverlay(CardSize);
		CardSlot->SetHorizontalAlignment(HAlign_Center);
		CardSlot->SetVerticalAlignment(VAlign_Center);
		CardSlot->SetPadding(FMargin(24.f));

		UOverlay* CardStack = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), *(P + TEXT("_CardStack")));
		CardSize->SetContent(CardStack);

		UBorder* CardShadow = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), *(P + TEXT("_CardShadow")));
		CardShadow->SetBrush(RoundedBox(FLinearColor(Navy.R, Navy.G, Navy.B, 0.9f), 30.f, Navy, 0.f));
		UOverlaySlot* ShadowSlot = CardStack->AddChildToOverlay(CardShadow);
		ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
		ShadowSlot->SetVerticalAlignment(VAlign_Fill);
		ShadowSlot->SetPadding(FMargin(8.f, 10.f, 0.f, 0.f));

		UBorder* Card = MakeCard(Tree, *(P + TEXT("_Card")), CreamSoft, 30.f, 5.f, FMargin(32.f, 26.f, 32.f, 28.f));
		UOverlaySlot* MainSlot = CardStack->AddChildToOverlay(Card);
		MainSlot->SetHorizontalAlignment(HAlign_Fill);
		MainSlot->SetVerticalAlignment(VAlign_Fill);
		MainSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 10.f));

		UVerticalBox* Outer = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_Outer")));
		Card->SetContent(Outer);

		// 헤더
		UHorizontalBox* Header = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *(P + TEXT("_Header")));
		UVerticalBox* TitleCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_TitleCol")));

		if (!Subtitle.IsEmpty())
		{
			UTextBlock* SubText = nullptr;
			UBorder* SubBadge = MakeBadge(Tree, *(P + TEXT("_SubBadge")), Subtitle, AccentColor, FLinearColor::White, 12, SubText, FMargin(12.f, 4.f), 2.5f);
			Shell.SubtitleText = SubText;
			UVerticalBoxSlot* SubSlot = TitleCol->AddChildToVerticalBox(SubBadge);
			SubSlot->SetHorizontalAlignment(HAlign_Left);
		}

		Shell.TitleText = MakeCartoonText(Tree, *(P + TEXT("_Title")), Title, 38, Navy, FLinearColor::White, 0, TEXT("ExtraBold"), 0.f);
		Shell.TitleText->SetJustification(ETextJustify::Left);
		UVerticalBoxSlot* TitleSlot = TitleCol->AddChildToVerticalBox(Shell.TitleText);
		TitleSlot->SetHorizontalAlignment(HAlign_Left);
		TitleSlot->SetPadding(FMargin(2.f, 8.f, 0.f, 0.f));

		UHorizontalBoxSlot* TitleColSlot = Header->AddChildToHorizontalBox(TitleCol);
		TitleColSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleColSlot->SetVerticalAlignment(VAlign_Center);

		if (bIncludeCloseButton)
		{
			UButton* CloseBtn = nullptr;
			UWidget* CloseWidget = MakeCloseButton(Tree, *(P + TEXT("_Close")), CloseBtn);
			Shell.CloseButton = CloseBtn;
			UHorizontalBoxSlot* CloseSlot = Header->AddChildToHorizontalBox(CloseWidget);
			CloseSlot->SetVerticalAlignment(VAlign_Top);
			CloseSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}

		AddRow(Outer, Header, 0.f);
		AddRow(Outer, MakeDivider(Tree, *(P + TEXT("_HeaderLine")), FLinearColor(Navy.R, Navy.G, Navy.B, 0.14f), 2.5f), 14.f);

		Shell.Body = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *(P + TEXT("_Body")));
		AddRow(Outer, Shell.Body, 18.f);

		return Shell;
	}

	UWidget* MakeDot(UWidgetTree* Tree, const FName Name, const FLinearColor& Color, float Size)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_Box")));
		Box->SetWidthOverride(Size);
		Box->SetHeightOverride(Size);
		UBorder* Dot = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Dot->SetBrush(RoundedBox(Color, Size * 0.5f, Navy, 2.f));
		Box->SetContent(Dot);
		return Box;
	}

	UWidget* MakeDivider(UWidgetTree* Tree, const FName Name, const FLinearColor& Color, float Thickness)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_Box")));
		Box->SetHeightOverride(Thickness);
		UBorder* Line = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Line->SetBrush(RoundedBox(Color, Thickness * 0.5f, Color, 0.f));
		Box->SetContent(Line);
		return Box;
	}

	void AddRow(UVerticalBox* Box, UWidget* Widget, float Top, EHorizontalAlignment Align)
	{
		UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Widget);
		VSlot->SetHorizontalAlignment(Align);
		VSlot->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
	}

	void AddHSpacer(UHorizontalBox* Box, float Width)
	{
		USpacer* Gap = Box->GetOuter()->IsA<UWidgetTree>()
			? Cast<UWidgetTree>(Box->GetOuter())->ConstructWidget<USpacer>(USpacer::StaticClass())
			: NewObject<USpacer>(Box);
		Gap->SetSize(FVector2D(Width, 1.f));
		Box->AddChildToHorizontalBox(Gap);
	}
}
