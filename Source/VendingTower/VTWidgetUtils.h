#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"
#include "Types/SlateEnums.h"

struct FKey;
class UBorder;
class UButton;
class UEditableTextBox;
class UFont;
class UHorizontalBox;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UWidgetTree;

namespace VTWidgetUtils
{
	/** 프로젝트에 포함된 NanumSquare(L/R/B/EB) 런타임 폰트 패밀리를 돌려준다 */
	VENDINGTOWER_API UFont* GetNanumSquareFont();

	/** NanumSquare 패밀리로 FSlateFontInfo 생성 (Typeface: Light / Regular / Bold / ExtraBold) */
	VENDINGTOWER_API FSlateFontInfo MakeFont(int32 Size, FName Typeface = TEXT("Regular"),
		int32 OutlineSize = 0, const FLinearColor& OutlineColor = FLinearColor::Transparent);

	/** 안내에 쓰는 키 이름: 좌클릭, SPACE, 게임패드 A 등 */
	VENDINGTOWER_API FText GetKeyName(const FKey& Key);

	/** 기본 레이아웃용 글자 위젯 하나 (NanumSquare 적용) */
	VENDINGTOWER_API UTextBlock* MakeText(UWidgetTree* Tree, const FName Name, const FText& Text, int32 Size,
		const FLinearColor& Color = FLinearColor::White, FName Typeface = TEXT("Bold"));
}

/** 타이틀·팝업·대기실·HUD·ESC 메뉴가 같이 쓰는 말랑한 카툰 스타일 */
namespace VTCartoon
{
	extern VENDINGTOWER_API const FLinearColor Navy;
	extern VENDINGTOWER_API const FLinearColor NavySoft;
	extern VENDINGTOWER_API const FLinearColor Coral;
	extern VENDINGTOWER_API const FLinearColor CoralDark;
	extern VENDINGTOWER_API const FLinearColor Sky;
	extern VENDINGTOWER_API const FLinearColor SkySoft;
	extern VENDINGTOWER_API const FLinearColor Honey;
	extern VENDINGTOWER_API const FLinearColor Mint;
	extern VENDINGTOWER_API const FLinearColor MintSoft;
	extern VENDINGTOWER_API const FLinearColor Cream;
	extern VENDINGTOWER_API const FLinearColor CreamSoft;
	extern VENDINGTOWER_API const FLinearColor Paper;
	extern VENDINGTOWER_API const FLinearColor Muted;
	extern VENDINGTOWER_API const FLinearColor OverlayDim;

	VENDINGTOWER_API UTextBlock* MakeCartoonText(UWidgetTree* Tree, const FName Name, const FText& Label, int32 Size,
		const FLinearColor& Color, const FLinearColor& Outline, int32 OutlineSize,
		FName Typeface = TEXT("Bold"), float ShadowOffsetY = -1.f);

	VENDINGTOWER_API FSlateRoundedBoxBrush RoundedBox(const FLinearColor& Fill, float Radius,
		const FLinearColor& OutlineColor, float OutlineWidth = 4.f);

	VENDINGTOWER_API FSlateRoundedBoxBrush PillBox(const FLinearColor& Fill, const FLinearColor& OutlineColor, float OutlineWidth = 2.5f);

	VENDINGTOWER_API FSlateRoundedBoxBrush Pill(const FLinearColor& Fill, float Outline = 4.5f);

	/** 두꺼운 테두리 알약 버튼 + 아래쪽 하드 그림자. 돌려준 위젯을 화면에 넣고 OutButton 은 이벤트용 */
	VENDINGTOWER_API UWidget* MakePillButton(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, float Height, float Angle, UButton*& OutButton,
		FName Typeface = TEXT("Bold"), float HorizontalPadding = 22.f, float Radius = 28.f, float ShadowOffset = 6.f);

	/** 선택 상태에 따라 스타일이 바뀌는 알약 토글 버튼의 색을 갱신 */
	VENDINGTOWER_API void ApplyButtonColors(UButton* Button, const FLinearColor& Fill, const FLinearColor& TextColor,
		float Radius = 20.f, float Outline = 3.5f);

	/** 둥근 X 닫기 버튼 */
	VENDINGTOWER_API UWidget* MakeCloseButton(UWidgetTree* Tree, const FName Name, UButton*& OutButton);

	/** 작은 알약 뱃지/칩 */
	VENDINGTOWER_API UBorder* MakeBadge(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, UTextBlock*& OutText,
		const FMargin& Padding = FMargin(14.f, 5.f), float Outline = 2.5f);

	/** 카드 패널 (흰색/크림색 등 테두리 컨테이너) */
	VENDINGTOWER_API UBorder* MakeCard(UWidgetTree* Tree, const FName Name, const FLinearColor& Fill,
		float Radius = 22.f, float Outline = 3.5f, const FMargin& Padding = FMargin(20.f, 16.f),
		const FLinearColor& OutlineColor = FLinearColor::FromSRGBColor(FColor(0x28, 0x34, 0x5C)));

	/** 스타일이 적용된 텍스트 입력 박스 (NanumSquare Regular) */
	VENDINGTOWER_API UEditableTextBox* MakeInputBox(UWidgetTree* Tree, const FName Name, const FText& Hint,
		int32 FontSize = 20, const FMargin& Padding = FMargin(16.f, 12.f));

	/** 공통 팝업 창 껍데기: 반투명 네이비 배경 + 하드 그림자 스티커 카드 + 헤더(영문 칩/타이틀/X 버튼) + 본문 슬롯 */
	struct FModalShell
	{
		UOverlay* Root = nullptr;
		UVerticalBox* Body = nullptr;
		UButton* CloseButton = nullptr;
		UTextBlock* TitleText = nullptr;
		UTextBlock* SubtitleText = nullptr;
	};

	VENDINGTOWER_API FModalShell BuildModalShell(UWidgetTree* Tree, const FName Prefix, float Width,
		const FText& Subtitle, const FText& Title, const FLinearColor& AccentColor,
		float CardAngle = 0.f, bool bIncludeCloseButton = true, float DimAlpha = 0.56f);

	/** 작은 색 원 점 (상태 표시기용) */
	VENDINGTOWER_API UWidget* MakeDot(UWidgetTree* Tree, const FName Name, const FLinearColor& Color, float Size = 12.f);

	/** 얇은 가로 구분선 */
	VENDINGTOWER_API UWidget* MakeDivider(UWidgetTree* Tree, const FName Name, const FLinearColor& Color, float Thickness = 2.f);

	VENDINGTOWER_API void AddRow(UVerticalBox* Box, UWidget* Widget, float Top = 14.f, EHorizontalAlignment Align = HAlign_Fill);
	VENDINGTOWER_API void AddHSpacer(UHorizontalBox* Box, float Width);
}
