#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"
#include "Types/SlateEnums.h"
#include "Brushes/SlateRoundedBoxBrush.h"

class UTextBlock;
class UWidgetTree;

namespace VTWidgetUtils
{
	/** 기본 레이아웃용 글자 위젯 하나 */
	UTextBlock* MakeText(UWidgetTree* Tree, const FName Name, const FText& Text, int32 Size, const FLinearColor& Color = FLinearColor::White);
}

class UButton;
class UVerticalBox;
class UWidget;

/** 타이틀·ESC 메뉴가 같이 쓰는 말랑한 카툰 스타일 */
namespace VTCartoon
{
	extern const FLinearColor Navy;
	extern const FLinearColor Coral;
	extern const FLinearColor Sky;
	extern const FLinearColor Honey;
	extern const FLinearColor Mint;
	extern const FLinearColor Cream;

	UTextBlock* MakeCartoonText(UWidgetTree* Tree, const FName Name, const FText& Label, int32 Size, const FLinearColor& Color,
		const FLinearColor& Outline, int32 OutlineSize);

	FSlateRoundedBoxBrush Pill(const FLinearColor& Fill, float Outline = 5.f);

	/** 두꺼운 테두리 알약 버튼 + 아래쪽 그림자. 돌려준 위젯을 화면에 넣고 OutButton 은 이벤트용 */
	UWidget* MakePillButton(UWidgetTree* Tree, const FName Name, const FText& Label, const FLinearColor& Fill,
		const FLinearColor& TextColor, int32 FontSize, float Height, float Angle, UButton*& OutButton);

	void AddRow(UVerticalBox* Box, UWidget* Widget, float Top = 16.f, EHorizontalAlignment Align = HAlign_Fill);
}
