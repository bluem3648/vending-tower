#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "VTTutorial.generated.h"

class AVTGameMode;
class AVTPlayerController;
class AVTTower;
class AVTVendingCharacter;
class UBorder;
class UButton;
class UHorizontalBox;
class UInputAction;
class UStaticMeshComponent;
class UTextBlock;
class UVerticalBox;

/** 튜토리얼 화면: 위쪽 안내 한 줄, 멈췄을 때 큰 키 그림, 성공 도장, 목표 표시, 끝나면 다음에 할 일을 고르는 창 */
UCLASS()
class VENDINGTOWER_API UVTTutorialWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	void SetLesson(int32 Chapter, int32 NumChapters, const FText& Title, const FText& Line);
	/** 멈춘 화면: 눌러야 할 키들과 설명 한 줄 */
	void ShowPrompt(const TArray<FText>& Keys, const FText& Line, bool bAside = false);   // bAside: 가운데를 가리지 않게 왼쪽에
	void HidePrompt();
	void ShowStamp(const FText& Text);
	/** 목표 위치 표시. 화면 밖이면 가장자리에 붙는다 */
	void SetTarget(const TOptional<FVector>& World);
	void ShowFinished();
	bool IsPromptShown() const { return bPrompt; }

protected:
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

	UFUNCTION() void HandlePlayAI();
	UFUNCTION() void HandleMenu();
	UFUNCTION() void HandleHovered();

	UPROPERTY(Transient) TObjectPtr<UBorder> LessonCard;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LessonTitle;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LessonLine;
	UPROPERTY(Transient) TObjectPtr<UBorder> Dim;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PromptBox;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> KeyRow;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PromptLine;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Stamp;
	UPROPERTY(Transient) TObjectPtr<UBorder> TargetBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TargetText;
	UPROPERTY(Transient) TObjectPtr<UWidget> FinishedPanel;
	UPROPERTY(Transient) TObjectPtr<UButton> PlayAIButton;
	UPROPERTY(Transient) TObjectPtr<UButton> MenuButton;

	TOptional<FVector> Target;
	bool bPrompt = false;
	float PromptTime = 0.f;
	float StampLeft = 0.f;
};

/** 튜토리얼에서 배우는 순서. 하나가 끝나야 다음으로 간다 */
enum class EVTLesson : uint8
{
	Move, Jump, DoubleJump, PickSpot,
	Drop, StackMore,
	Approach, Combo, Guard,
	Dash, Throw, Hook,
	BreakTower, Done
};

/**
 * 혼자 하는 실제 한 판을 천천히 이끄는 튜토리얼 (맵 URL ?Tutorial=1, 게임모드가 만든다).
 * 새 조작이 나올 때마다 게임을 멈추고 키를 보여 준다. 그 키를 누르면 그 동작이 나가면서 이어진다.
 * 시간 제한이 없고 질 수 없다. ESC 메뉴에서 언제든 건너뛸 수 있다.
 */
UCLASS(NotPlaceable, Transient)
class VENDINGTOWER_API AVTTutorial : public AActor
{
	GENERATED_BODY()

public:
	AVTTutorial();

	/** 이 월드에서 진행 중인 튜토리얼. 없으면 null */
	static AVTTutorial* Get(const UWorld* World);

	virtual void Tick(float DeltaSeconds) override;

	EVTLesson GetLesson() const { return Lesson; }
	bool IsFrozen() const { return bFrozen; }
	const TArray<TObjectPtr<UInputAction>>& GetAskedActions() const { return AskedActions; }
	TOptional<FVector> GetTarget() const { return Target; }
	UVTTutorialWidget* GetWidget() const { return Widget; }
	static constexpr int32 NumChapters = 6;
	static constexpr int32 StackGoal = 3;
	static constexpr int32 ComboGoal = 4;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	AVTPlayerController* GetPlayer() const;
	void SetLesson(EVTLesson NewLesson);
	void RefreshText();
	void Praise();
	void Freeze(const TArray<UInputAction*>& Actions, const FText& Line);
	void Unfreeze();
	void SetTarget(const TOptional<FVector>& World);
	void TickLesson(AVTPlayerController& PC);
	void TickGuard(AVTVendingCharacter& Me, AVTVendingCharacter& Dummy);
	/** 조준선이 연습 상대에 맞았는지 */
	bool IsAimedAt(const AVTPlayerController& PC, const AVTVendingCharacter& Me, const AActor& What) const;
	FVector FindMoveGoal(const APawn& Pawn) const;

	EVTLesson Lesson = EVTLesson::Move;
	bool bStarted = false;
	bool bPrompted = false;      // 이 과목에서 멈춤 안내를 이미 했다
	bool bFrozen = false;
	bool bPhaseAsked = false;
	double LessonStart = 0.0;    // 게임 시각: 멈춘 동안은 흐르지 않는다
	double PunchStart = -1.0;
	double NextPunch = 0.0;
	int32 Count = 0;
	float LastDummyHealth = 0.f;
	TOptional<FVector> Target;

	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> AskedActions;
	UPROPERTY(Transient) TObjectPtr<UVTTutorialWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<AVTTower> EnemyTower;
	/** 목표 자리에 서는 빛기둥 */
	UPROPERTY(VisibleAnywhere, Category = "VT") TObjectPtr<UStaticMeshComponent> Beam;
};
