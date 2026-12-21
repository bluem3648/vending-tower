#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "VTLoadingSubsystem.generated.h"

class SVTLoadingScreen;
class UWorld;

/**
 * 게임 실행, 맵 이동(메인 메뉴 ↔ 아레나), 본게임 시작, 단계 카메라 전환 시
 * 실제 에셋 비동기 로드·카툰 필터 적용·셰이더/프레임 안정화 진행률(0→100%)과
 * 페이드인/페이드아웃 효과를 관리하는 서브시스템.
 */
UCLASS()
class VENDINGTOWER_API UVTLoadingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * 페이드인(0→1)이 끝난 뒤 TravelAction(OpenLevel / ClientTravel 등)을 실행하고,
	 * 도착 맵의 에셋·필터·화면을 100% 로드한 뒤 페이드아웃한다.
	 */
	void BeginTravel(const FText& StatusText, const FString& TargetMapHint, TFunction<void()> TravelAction);

	/**
	 * 대기실(방) → 본게임(탐색) 시작 시 짧은 페이드인/로딩 카드(0→100%)/페이드아웃을 재생한다.
	 */
	void BeginMatchStartTransition(const FText& StatusText);

	/**
	 * 탐색→쌓기, 쌓기→싸움, 결과→방 복귀 같은 빠른 카메라/액터 교체 순간에
	 * 타이머를 잡아먹지 않고 잠깐 어둡게 가렸다가 걷어내는 짧은 페이드 컷.
	 */
	void TriggerCameraCutFade(float TotalDuration = 0.30f);

	/** 맵 이동/트래블 실패 시 대기 중인 이동 콜백과 로딩 오버레이를 즉시 취소한다 */
	void CancelTravel();

	/** 현재 로딩 오버레이가 화면을 덮고 있는지 */
	UFUNCTION(BlueprintPure, Category = "VT|Loading")
	bool IsLoadingVisible() const { return State != ELoadState::Idle; }

	/** 맵 이름에 맞는 프리로드 에셋 목록(테스트에서도 검증용으로 사용) */
	static TArray<FSoftObjectPath> GetManifestForMap(const FString& MapName);

private:
	enum class ELoadState : uint8
	{
		Idle,
		FadingInToTravel,
		FadingInToMatchStart,
		Loading,
		HoldingFull,
		FadingOut,
		CameraCut,
	};

	bool ShouldUseLoadingUI() const;
	bool HandleTick(float DeltaTime);
	void EnsureOverlayAttached();
	void RemoveOverlay(bool bRestoreGameplayInput = false);
	void NotifyGameplayInputRestore();
	void SetupMoviePlayerScreen(const FText& StatusText);

	void HandlePreLoadMap(const FString& MapName);
	void HandlePostLoadMap(UWorld* LoadedWorld);

	void BeginLoadForWorld(UWorld* TargetWorld, const FString& MapNameOverride = FString());
	void CancelActiveLoad();
	void UpdateLoadProgress(float DeltaTime);
	FText PickRandomTip() const;
	static FText DefaultStatusForMap(const FString& MapName);

	TSharedPtr<SVTLoadingScreen> OverlayWidget;
	FStreamableManager StreamableManager;
	TSharedPtr<FStreamableHandle> ActiveLoadHandle;
	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostLoadMapHandle;

	ELoadState State = ELoadState::Idle;
	bool bPendingBootLoad = false;
	bool bShowCard = true;
	bool bExpectCartoonFilter = true;
	bool bAwaitingMapLoad = false;
	bool bQuickMatchStartMode = false;

	float CurrentAlpha = 0.f;
	float DisplayedProgress = 0.f;
	float TargetProgress = 0.f;
	float StateElapsed = 0.f;
	float AnimTime = 0.f;
	float CameraCutDuration = 0.30f;
	int32 SettleFramesRemaining = 0;

	FText ActiveStatus;
	FText ActiveTip;
	FString PendingMapHint;
	TFunction<void()> PendingTravelAction;
	TWeakObjectPtr<class UGameViewportClient> AttachedViewport;
};
