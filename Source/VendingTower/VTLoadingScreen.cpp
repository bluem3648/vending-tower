#include "VTLoadingScreen.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "VTWidgetUtils.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FString ResolveLoadingFontFile(const TCHAR* FileName)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("VendingTower/UI/Fonts") / FileName);
	}

	TSharedPtr<const FCompositeFont> BuildThreadSafeNanumCompositeFont()
	{
		TSharedRef<FCompositeFont> Comp = MakeShared<FCompositeFont>();
		auto TryAdd = [&Comp](const FName Name, const TCHAR* FileName)
		{
			const FString Path = ResolveLoadingFontFile(FileName);
			if (IFileManager::Get().FileExists(*Path))
			{
				Comp->DefaultTypeface.AppendFont(Name, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			}
		};
		TryAdd(TEXT("Light"), TEXT("NanumSquareL.ttf"));
		TryAdd(TEXT("Regular"), TEXT("NanumSquareR.ttf"));
		TryAdd(TEXT("Bold"), TEXT("NanumSquareB.ttf"));
		TryAdd(TEXT("ExtraBold"), TEXT("NanumSquareEB.ttf"));

		if (Comp->DefaultTypeface.Fonts.IsEmpty())
		{
			return nullptr;
		}
		Comp->FallbackTypeface.Typeface = FCoreStyle::GetDefaultFont()->DefaultTypeface;
		Comp->FallbackTypeface.ScalingFactor = 1.f;
		return Comp;
	}

	// VTWidgetUtils 와 같은 카툰 팔레트 (MoviePlayer 스레드에서도 안전하도록 값 복사)
	const FLinearColor LoadNavy      = FLinearColor::FromSRGBColor(FColor(0x28, 0x34, 0x5C));
	const FLinearColor LoadNavyDeep  = FLinearColor::FromSRGBColor(FColor(0x18, 0x22, 0x40));
	const FLinearColor LoadNavySoft  = FLinearColor::FromSRGBColor(FColor(0x3E, 0x4E, 0x7E));
	const FLinearColor LoadCoral     = FLinearColor::FromSRGBColor(FColor(0xFF, 0x6B, 0x5B));
	const FLinearColor LoadSky       = FLinearColor::FromSRGBColor(FColor(0x55, 0x9C, 0xFF));
	const FLinearColor LoadHoney     = FLinearColor::FromSRGBColor(FColor(0xFF, 0xB8, 0x2E));
	const FLinearColor LoadMint      = FLinearColor::FromSRGBColor(FColor(0x5C, 0xC9, 0x8A));
	const FLinearColor LoadCreamSoft = FLinearColor::FromSRGBColor(FColor(0xFF, 0xF7, 0xDF));
	const FLinearColor LoadPaper     = FLinearColor::FromSRGBColor(FColor(0xFF, 0xFD, 0xF7));
	const FLinearColor LoadMuted     = FLinearColor::FromSRGBColor(FColor(0x69, 0x75, 0x96));

	// 정적 브러시 보관 (Slate FSlateBorder 는 포인터를 참조하므로 위젯 수명 동안 안전하게 유지)
	const FSlateRoundedBoxBrush GBackdropBrush(LoadNavyDeep, 0.f);
	const FSlateRoundedBoxBrush GCardShadowBrush(FLinearColor(0.06f, 0.09f, 0.19f, 0.92f), 30.f);
	const FSlateRoundedBoxBrush GCardBrush(LoadCreamSoft, 30.f, LoadNavy, 5.f);
	const FSlateRoundedBoxBrush GEyebrowBrush(LoadCoral, LoadNavy, 2.5f);
	const FSlateRoundedBoxBrush GTrackBrush(LoadPaper, LoadNavy, 3.5f);
	const FSlateRoundedBoxBrush GFillBrush(LoadCoral, FLinearColor::Transparent, 0.f);
	const FSlateRoundedBoxBrush GFillCompleteBrush(LoadMint, FLinearColor::Transparent, 0.f);
	const FSlateRoundedBoxBrush GTipPillBrush(LoadPaper, LoadNavy, 2.5f);
	const FSlateRoundedBoxBrush GDotsBrush[3] = {
		FSlateRoundedBoxBrush(LoadCoral, LoadNavy, 2.f),
		FSlateRoundedBoxBrush(LoadHoney, LoadNavy, 2.f),
		FSlateRoundedBoxBrush(LoadSky, LoadNavy, 2.f),
	};
}

FSlateFontInfo SVTLoadingScreen::MakeLoadingFont(float Size, FName Typeface) const
{
	if (!bForMoviePlayer && IsInGameThread())
	{
		return VTWidgetUtils::MakeFont(FMath::RoundToInt(Size), Typeface);
	}
	if (ThreadSafeFont.IsValid())
	{
		FSlateFontInfo Info(ThreadSafeFont, Size, Typeface);
		Info.FontFallback = EFontFallback::FF_Max;
		return Info;
	}
	return FCoreStyle::GetDefaultFontStyle(Typeface == TEXT("ExtraBold") ? TEXT("Bold") : Typeface, FMath::RoundToInt(Size));
}

void SVTLoadingScreen::Construct(const FArguments& InArgs)
{
	bForMoviePlayer = InArgs._bForMoviePlayer;
	if (bForMoviePlayer || !IsInGameThread())
	{
		ThreadSafeFont = BuildThreadSafeNanumCompositeFont();
	}

	// 타이틀 컬러 글자 ("Vending Tower") — 카드 내부 폭(510px) 안에 여유롭게 들어가도록 크기 조정
	const FString TitleStr = InArgs._InitialTitle.ToString();
	const FLinearColor TitlePalette[] = { LoadCoral, LoadNavy, LoadSky, LoadNavy, LoadHoney, LoadCoral, LoadNavy, LoadSky, LoadNavy, LoadHoney, LoadCoral, LoadNavy };
	TSharedRef<SHorizontalBox> TitleBox = SNew(SHorizontalBox);
	for (int32 i = 0; i < TitleStr.Len(); ++i)
	{
		const FString Ch = TitleStr.Mid(i, 1);
		if (Ch == TEXT(" "))
		{
			TitleBox->AddSlot().AutoWidth()[SNew(SSpacer).Size(FVector2D(10.f, 1.f))];
			continue;
		}
		FSlateFontInfo LetterFont = MakeLoadingFont(36.f, TEXT("ExtraBold"));
		LetterFont.OutlineSettings.OutlineSize = 3;
		LetterFont.OutlineSettings.OutlineColor = FLinearColor::White;
		TitleBox->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(0.5f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Ch))
				.Font(LetterFont)
				.ColorAndOpacity(TitlePalette[i % UE_ARRAY_COUNT(TitlePalette)])
				.ShadowOffset(FVector2D(0.f, 2.5f))
				.ShadowColorAndOpacity(FLinearColor(LoadNavy.R, LoadNavy.G, LoadNavy.B, 0.25f))
			];
	}

	// 통통 튀는 자판기 캔 점 3개
	TSharedRef<SHorizontalBox> DotsRow = SNew(SHorizontalBox);
	for (int32 i = 0; i < 3; ++i)
	{
		TSharedRef<SWidget> Dot = SNew(SBox)
			.WidthOverride(14.f)
			.HeightOverride(14.f)
			[
				SNew(SBorder)
				.BorderImage(&GDotsBrush[i])
			];
		Dots[i] = Dot;
		DotsRow->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(i == 0 ? 0.f : 8.f, 0.f, 0.f, 0.f))
			[
				Dot
			];
	}

	ChildSlot
	[
		SAssignNew(BackdropBorder, SBorder)
		.BorderImage(&GBackdropBrush)
		.Padding(FMargin(24.f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(CardRoot, SBox)
			.WidthOverride(590.f)
			[
				SNew(SOverlay)
				// 카드 하드 그림자
				+ SOverlay::Slot()
				.Padding(FMargin(8.f, 10.f, 0.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(&GCardShadowBrush)
				]
				// 메인 크림 카드
				+ SOverlay::Slot()
				.Padding(FMargin(0.f, 0.f, 8.f, 10.f))
				[
					SNew(SBorder)
					.BorderImage(&GCardBrush)
					.Padding(FMargin(36.f, 28.f, 36.f, 26.f))
					[
						SNew(SVerticalBox)
						// 상단 배지 + 점 3개
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							[
								SNew(SBorder)
								.BorderImage(&GEyebrowBrush)
								.Padding(FMargin(14.f, 5.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("LOADING")))
									.Font(MakeLoadingFont(12.f, TEXT("ExtraBold")))
									.ColorAndOpacity(FLinearColor::White)
								]
							]
							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							[
								SNew(SSpacer)
							]
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							[
								DotsRow
							]
						]
						// 타이틀
						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(FMargin(0.f, 14.f, 0.f, 18.f))
						[
							TitleBox
						]
						// 상태 문구 + 퍼센트
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(2.f, 0.f, 2.f, 8.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							.VAlign(VAlign_Center)
							[
								SAssignNew(StatusText, STextBlock)
								.Text(InArgs._InitialStatus)
								.Font(MakeLoadingFont(17.f, TEXT("Bold")))
								.ColorAndOpacity(LoadNavy)
							]
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							[
								SAssignNew(PercentText, STextBlock)
								.Text(FText::FromString(TEXT("0%")))
								.Font(MakeLoadingFont(20.f, TEXT("ExtraBold")))
								.ColorAndOpacity(LoadCoral)
							]
						]
						// 알약형 진행률 바
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SAssignNew(ProgressTrackBox, SBox)
							.HeightOverride(28.f)
							[
								SNew(SBorder)
								.BorderImage(&GTrackBrush)
								.Padding(FMargin(4.f))
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot()
									.FillWidth(TAttribute<float>::CreateLambda([this]() { return FMath::Clamp(DisplayedProgress, 0.f, 1.f); }))
									[
										SAssignNew(ProgressFill, SBorder)
										.BorderImage(&GFillBrush)
									]
									+ SHorizontalBox::Slot()
									.FillWidth(TAttribute<float>::CreateLambda([this]() { return 1.f - FMath::Clamp(DisplayedProgress, 0.f, 1.f); }))
									[
										SNew(SSpacer)
									]
								]
							]
						]
						// 하단 팁 알약
						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(FMargin(0.f, 18.f, 0.f, 0.f))
						[
							SNew(SBorder)
							.BorderImage(&GTipPillBrush)
							.Padding(FMargin(16.f, 7.f))
							[
								SAssignNew(TipText, STextBlock)
								.Text(InArgs._InitialTip.IsEmpty()
									? FText::FromString(TEXT("팁: 캔을 정중앙에 'PERFECT!'로 놓으면 내구도가 1.5배가 됩니다"))
									: InArgs._InitialTip)
								.Font(MakeLoadingFont(13.f, TEXT("Regular")))
								.ColorAndOpacity(LoadNavySoft)
								.Justification(ETextJustify::Center)
							]
						]
					]
				]
			]
		]
	];
}

void SVTLoadingScreen::UpdateVisuals(float InOpacity, float InProgress, const FText& InStatus, bool bShowCard, float InAnimTime)
{
	DisplayedOpacity = FMath::Clamp(InOpacity, 0.f, 1.f);
	DisplayedProgress = FMath::Clamp(InProgress, 0.f, 1.f);
	bCardVisible = bShowCard;

	SetRenderOpacity(DisplayedOpacity);
	SetVisibility(DisplayedOpacity > 0.01f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);

	if (CardRoot.IsValid())
	{
		CardRoot->SetVisibility(bShowCard ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (StatusText.IsValid())
	{
		StatusText->SetText(InStatus);
	}
	const int32 Percent = FMath::Clamp(FMath::RoundToInt(DisplayedProgress * 100.f), 0, 100);
	if (PercentText.IsValid())
	{
		PercentText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), Percent)));
		PercentText->SetColorAndOpacity(Percent >= 100 ? LoadMint : LoadCoral);
	}
	if (ProgressFill.IsValid())
	{
		ProgressFill->SetBorderImage(Percent >= 100 ? &GFillCompleteBrush : &GFillBrush);
	}
	for (int32 i = 0; i < 3; ++i)
	{
		if (Dots[i].IsValid())
		{
			const float Bounce = FMath::Max(0.f, FMath::Sin(InAnimTime * 5.2f - i * 0.9f));
			Dots[i]->SetRenderTransform(FSlateRenderTransform(FVector2D(0.f, -6.f * Bounce)));
		}
	}
}

void SVTLoadingScreen::SetTip(const FText& InTip)
{
	if (TipText.IsValid())
	{
		TipText->SetText(InTip);
	}
}
