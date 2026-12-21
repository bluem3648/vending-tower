#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTTypes.h"
#include "VTHUDWidget.generated.h"

class UBorder;
class UProgressBar;
class UTextBlock;

/**
 * 매치 HUD: 단계 이름, 남은 시간, 내 탑 높이, 맨 위 아이템 HP, 단계 배너, 착지 판정 글자.
 * 블루프린트 자식: WBP_VT_HUD.
 * WBP 디자이너가 비어 있으면 코드가 기본 레이아웃을 만든다.
 * 직접 꾸미려면 아래 이름 그대로 TextBlock 을 만들면 그걸 쓴다 (BindWidgetOptional).
 */
UCLASS()
class VENDINGTOWER_API UVTHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	void HandlePhaseChanged(EVTMatchPhase NewPhase);
	void ShowLandingGrade(EVTLandingGrade Grade);

	/** 단계 이름 (BP 에서 바꿀 수 있게 열어 둔다) */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "VT|UI")
	FText GetPhaseName(EVTMatchPhase Phase) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "VT|UI")
	FText GetPhaseBanner(EVTMatchPhase Phase) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "VT|UI")
	FText GetLandingGradeText(EVTLandingGrade Grade) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT|UI")
	float BannerSeconds = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT|UI")
	float LandingGradeSeconds = 0.85f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildDefaultLayout();
	void Refresh();
	void HideBanner();
	void HideGrade();
	FText GetControlsHint(EVTMatchPhase Phase) const;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> PhaseText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> TimeText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> HeightText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> TopHPText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> BannerText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> GradeText;

	UPROPERTY(Transient) TObjectPtr<UBorder> PhaseBadge;
	UPROPERTY(Transient) TObjectPtr<UBorder> TowerCard;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> TopHPBar;
	UPROPERTY(Transient) TObjectPtr<UBorder> BannerCard;
	UPROPERTY(Transient) TObjectPtr<UBorder> HintCard;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;

	FTimerHandle RefreshTimer;
	FTimerHandle BannerTimer;
	FTimerHandle GradeTimer;
	int32 LastCountdownSecond = -1;
	EVTMatchPhase LastCountdownPhase = EVTMatchPhase::WaitingForPlayers;
};
