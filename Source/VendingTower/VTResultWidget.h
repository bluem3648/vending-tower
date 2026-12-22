#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTResultWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;

/**
 * 결과 화면: 승리 / 패배 / 무승부, 최대 3인의 최종 탑 높이 순위, 방 복귀 카운트다운 및 버튼.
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

	/** 승패 글자와 배너 색. 상대 탑을 먼저 보여주는 화면도 같이 쓴다 */
	static FText GetOutcome(const class APlayerController* PC, FLinearColor& OutFill, FLinearColor& OutText);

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

	struct FRankCard
	{
		UBorder* Card = nullptr;
		UTextBlock* RankText = nullptr;
		UTextBlock* NameText = nullptr;
		UTextBlock* HeightText = nullptr;
		UTextBlock* WinsText = nullptr;
	};

	UPROPERTY(Transient) TObjectPtr<UBorder> OutcomeBanner;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountdownText;
	UPROPERTY(Transient) TObjectPtr<UButton> ReturnButton;
	UPROPERTY(Transient) TObjectPtr<UButton> LeaveButton;

	FRankCard RankCards[3];
	FTimerHandle CountdownTimer;
	/** 보여준 뒤에 상대가 나가면 다음 판이 없어진다: 그때 화면을 다시 그린다 */
	bool bShownSeriesOver = true;
};
