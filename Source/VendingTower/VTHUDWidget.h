#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTTypes.h"
#include "VTHUDWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UImage;
class UProgressBar;
class USizeBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UWidget;

/**
 * 매치 HUD: 단계 이름, 남은 시간, 내 탑 높이, 맨 위 아이템 HP, 단계 배너, 착지 판정 글자,
 * 싸움 단계의 왼쪽 아래 내 HP 명판 + 스킬 칸(SHIFT 돌진 · Q 갈고리 · E 던지기), 맞았을 때 화면 테두리 빨간 번쩍임.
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

	/** 맞았을 때 화면 테두리 빨간 번쩍임이 사라지는 시간(초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT|UI")
	float HitVignetteSeconds = 0.55f;

	/**
	 * UI 그림 불러오기: /Game/VendingTower/UI/<Name> (vt_build_content.py 의 ui 단계로 임포트) 이 있으면 그걸,
	 * 없으면 에디터에서 Art/Source/UI/<Name>.png 를 바로 읽는다. 둘 다 없으면 nullptr.
	 */
	static UTexture2D* LoadUITexture(const FString& Name);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void BuildDefaultLayout();
	/** 왼쪽 아래 HP 명판 + 스킬 칸, 화면 테두리 번쩍임. WBP 디자이너로 꾸민 HUD 에도 캔버스면 덧붙인다 */
	void BuildFighterLayout(UCanvasPanel* Root);
	void TickFighter(float DeltaSeconds);
	UWidget* MakeSkillSlot(int32 Skill, const FString& Icon, const FText& Key);
	/** 내 색 순서(0 빨강 HOT PUNCH, 1 파랑 ICE KICK, 2 초록). 캐릭터 머티리얼과 같은 규칙 */
	int32 GetLocalTeamIndex() const;

public:
	/** 0 빨강, 1 파랑, 2 초록 */
	static FLinearColor GetTeamColor(int32 Team);

protected:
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

	/** 여러 판 승부의 점수 (한 판이면 숨김) */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ScoreBadge;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ScoreText;
	UPROPERTY(Transient) TObjectPtr<UBorder> TowerCard;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> TopHPBar;
	UPROPERTY(Transient) TObjectPtr<UBorder> BannerCard;
	UPROPERTY(Transient) TObjectPtr<UBorder> HintCard;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;

	// ---- 싸움: 왼쪽 아래 HP 명판 + 스킬 칸
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> LeftStack;
	UPROPERTY(Transient) TObjectPtr<UWidget> FighterPanel;
	UPROPERTY(Transient) TObjectPtr<UImage> PortraitImage;
	UPROPERTY(Transient) TObjectPtr<UBorder> PortraitFallback;
	UPROPERTY(Transient) TObjectPtr<UBorder> NameBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> HPBar;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> HPLagBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HPText;
	UPROPERTY(Transient) TArray<TObjectPtr<UWidget>> SkillSlots;
	UPROPERTY(Transient) TArray<TObjectPtr<USizeBox>> SkillShades;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> SkillSeconds;
	UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> SkillKeys;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> SkillKeyTexts;
	UPROPERTY(Transient) TObjectPtr<UWidget> HitVignette;

	float DisplayHealth = -1.f;   // 지난 프레임의 내 HP (줄어들면 번쩍)
	float LagHealth = -1.f;       // 하얀 잔상 막대: 잠깐 머물렀다 따라 내려온다
	float LagHold = 0.f;
	float VignetteAlpha = 0.f;
	float VignettePeak = 0.f;
	float LowHPTime = 0.f;
	int32 PortraitTeam = -1;
	TArray<float> SkillPop;       // 쿨타임이 끝난 칸이 톡 튀는 남은 시간
	TArray<bool> SkillWasReady;

	FTimerHandle RefreshTimer;
	FTimerHandle BannerTimer;
	FTimerHandle GradeTimer;
	int32 LastCountdownSecond = -1;
	EVTMatchPhase LastCountdownPhase = EVTMatchPhase::WaitingForPlayers;
};
