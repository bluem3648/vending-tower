#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class UTextBlock;
class UWidgetTree;

namespace VTWidgetUtils
{
	/** 기본 레이아웃용 글자 위젯 하나 */
	UTextBlock* MakeText(UWidgetTree* Tree, const FName Name, const FText& Text, int32 Size, const FLinearColor& Color = FLinearColor::White);
}
