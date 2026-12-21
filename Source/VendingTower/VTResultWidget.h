#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTResultWidget.generated.h"

class UTextBlock;

/**
 * 결과 화면: 승리 / 패배 / 무승부와 두 사람의 최종 탑 높이.
 * 블루프린트 자식: WBP_VT_Result. 꾸미는 방법은 WBP_VT_HUD 와 같다.
 */
UCLASS()
class VENDINGTOWER_API UVTResultWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** 결과 단계가 되면 컨트롤러가 부른다 */
	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void ShowResult();

protected:
	void BuildDefaultLayout();

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> OutcomeText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> MyHeightText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> OpponentHeightText;
};
