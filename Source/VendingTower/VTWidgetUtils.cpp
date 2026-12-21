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
