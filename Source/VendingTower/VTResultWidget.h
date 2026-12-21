#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTResultWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;

/**
 * 결과 화면: 승리 / 패배 / 무승부, 두 사람의 최종 탑 높이, 방 복귀 카운트다운 및 버튼.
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
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildDefaultLayout();
	void RefreshCountdown();

	UFUNCTION() void HandleReturnToRoomClicked();
	UFUNCTION() void HandleLeaveClicked();

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> OutcomeText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> MyHeightText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> OpponentHeightText;

	UPROPERTY(Transient) TObjectPtr<UBorder> OutcomeBanner;
	UPROPERTY(Transient) TObjectPtr<UBorder> MyCard;
	UPROPERTY(Transient) TObjectPtr<UBorder> OpponentCard;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MyCrownText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OppCrownText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountdownText;
	UPROPERTY(Transient) TObjectPtr<UButton> ReturnButton;
	UPROPERTY(Transient) TObjectPtr<UButton> LeaveButton;

	FTimerHandle CountdownTimer;
};
