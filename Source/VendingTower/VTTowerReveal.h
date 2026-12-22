#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "VTGameState.h"
#include "VTTowerReveal.generated.h"

class ACameraActor;
class UBorder;
class USceneCaptureComponent2D;
class UTextBlock;
class UTextureRenderTarget2D;

/** 결과 단계 앞부분에 상대 탑 화면 위에 뜨는 글자: 승패, 탑 주인 이름표. 아무 데나 누르면 순위표로 넘어간다 */
UCLASS()
class VENDINGTOWER_API UVTTowerRevealWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	void ShowTowers(const FText& Outcome, const FLinearColor& OutcomeFill, const TArray<FVTTowerRecord>& Towers);

	FSimpleDelegate OnSkip;

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
};

/**
 * 경기가 끝나면 상대 탑이 있던 자리를 끝난 순간의 모습 그대로 보여준다. 이 기기에만 있는 액터.
 * 상대가 하나면 화면 전체, 둘이면 좌우로 나눈다. 카메라는 막히지 않은 쪽에서 탑 둘레를 천천히 돈다.
 * 지우면 화면이 원래대로 돌아온다.
 */
UCLASS(NotPlaceable, Transient)
class VENDINGTOWER_API AVTTowerReveal : public AActor
{
	GENERATED_BODY()

public:
	AVTTowerReveal();

	/** 이 플레이어에게 보여줄 상대 탑이 있으면 시작한다. 없으면 null */
	static AVTTowerReveal* Begin(APlayerController* PC, const FText& Outcome, const FLinearColor& OutcomeFill);
	/** 순위표가 뜨기 전까지 탑만 보여주는 시간(초) */
	static float GetSeconds(const AVTGameState& GS);

	virtual void Tick(float DeltaSeconds) override;
	/** 화면을 나눴을 때 탑 화면을 그린다 (HUD 가 부른다) */
	void DrawSplit(class AHUD& HUD, float Width, float Height) const;
	void HideLabels();

	int32 GetTowerCount() const { return Views.Num(); }
	UVTTowerRevealWidget* GetWidget() const { return Widget; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend class FVTTowerRevealTest;

	struct FView
	{
		FVector Focus = FVector::ZeroVector;
		FVector Foot = FVector::ZeroVector;
		float Distance = 700.f;
		float Pitch = 20.f;
		float FromYaw = 0.f;
		float ToYaw = 0.f;
		float Current = -1.f;    // 지금 카메라 거리
	};

	void AddView(const FVTTowerRecord& Tower);
	FTransform UpdateView(FView& View, float DeltaSeconds) const;
	bool Sweep(const FVector& From, const FVector& To, FHitResult& Hit) const;

	TArray<FView> Views;
	float Elapsed = 0.f;

	UPROPERTY(Transient) TObjectPtr<APlayerController> Viewer;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneCaptureComponent2D>> Captures;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> Targets;
	UPROPERTY(Transient) TObjectPtr<UVTTowerRevealWidget> Widget;
};
