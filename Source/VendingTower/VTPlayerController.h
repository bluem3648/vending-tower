#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "VTTypes.h"
#include "VTPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UVTHUDWidget;
class AVTTowerReveal;
class UVTResultWidget;
class UVTRoomWidget;
class UVTPauseMenuWidget;
class UInputModifierScalar;
class UVTTutorialWidget;

/**
 * 매치 중 플레이어 컨트롤러.
 * A: UI 생성·갱신(대기실·HUD·결과·ESC 메뉴) / B: 단계별 입력 매핑 교체
 * 블루프린트 자식: BP_VT_PlayerController
 */
UCLASS()
class VENDINGTOWER_API AVTPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTHUDWidget> HUDWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTRoomWidget> RoomWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTResultWidget> ResultWidgetClass;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTHUDWidget> HUDWidget;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTRoomWidget> RoomWidget;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTResultWidget> ResultWidget;

	/** ESC 메뉴 위젯 클래스. 비우면 C++ 기본 모양 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|UI")
	TSubclassOf<UVTPauseMenuWidget> PauseMenuClass;

	UPROPERTY(BlueprintReadOnly, Category = "VT|UI")
	TObjectPtr<UVTPauseMenuWidget> PauseMenu;

	/** ESC(또는 Tab) 로 여닫는다. 열려 있으면 캐릭터 입력은 막히고 마우스 커서가 보인다. 매치는 계속 진행 */
	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void TogglePauseMenu();

	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void ClosePauseMenu();

	UFUNCTION(BlueprintPure, Category = "VT|UI")
	bool IsPauseMenuOpen() const { return PauseMenu != nullptr && bPauseMenuOpen; }

	/** 대기실 준비 상태 토글 요청 (서버) */
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	/** 방장이 대기실에서 매치 시작 요청 (서버) */
	UFUNCTION(Server, Reliable)
	void ServerRequestStartMatch();

	/** 방장이 대기실에서 단계 시간을 한 칸 바꾸는 요청 (서버) */
	UFUNCTION(Server, Reliable)
	void ServerStepRoomTime(uint8 Which, bool bUp);

	/** 방장이 결과 화면에서 즉시 방 복귀 요청 (서버) */
	UFUNCTION(Server, Reliable)
	void ServerRequestReturnToRoom();

	/** 설정에 저장된 마우스 감도를 마우스 시점 입력에 적용 */
	void ApplyMouseSensitivity();

	/** 로딩 오버레이 해제·폰 빙의 직후 게임플레이 입력 모드와 뷰포트 포커스를 복구 */
	void RestoreGameplayInputMode();

	/** 튜토리얼이 멈췄을 때: 이 조작만 받는다. 비우면 원래대로 */
	void SetOnlyActions(const TArray<UInputAction*>& Actions);
	/** 이 조작들의 키 이름. 마지막으로 쓴 장치(키보드·마우스 또는 게임패드)에 맞춘다 */
	TArray<FText> GetKeyNames(const TArray<UInputAction*>& Actions) const;
	/** 이 조작의 첫 번째 키 (이동은 앞으로 가는 키) */
	FKey FindKey(const UInputAction* Action, bool bGamepad) const;
	bool IsUsingGamepad() const { return bUsingGamepad; }
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	/** 튜토리얼이 끝나고 고르는 창에 마우스와 키보드를 넘긴다 */
	void ShowTutorialMenu();
	UPROPERTY(Transient)
	TObjectPtr<UVTTutorialWidget> TutorialWidget;

	/**
	 * 단계가 바뀌면 이 기기에서 한 번 (로컬 컨트롤러만). C++ 입력 전환 뒤 BP 연출을 추가할 수 있다.
	 * UI 처리는 C++ 에서 이미 끝난 뒤에 불리므로 Parent 호출이 필요 없다.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "VT")
	void OnPhaseChanged(EVTMatchPhase NewPhase);

	/**
	 * 착지 판정 글자("PERFECT!" 등)를 이 플레이어 화면 중앙에 0.8초 띄운다.
	 * 서버에서 불러도 되고(해당 클라이언트로 전달됨), 로컬에서 불러도 된다.
	 */
	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void ShowLandingGrade(EVTLandingGrade Grade);

	/** 세션을 지우고 메인 메뉴로 보낸다 */
	UFUNCTION(Client, Reliable)
	void ClientLeaveMatch();

	/** 서버(탑)가 보낸 착지 판정을 받은 뒤 BP 연출용. HUD 글자는 이미 떠 있다 */
	UFUNCTION(BlueprintImplementableEvent, Category = "VT")
	void ReceiveLandingGrade(EVTLandingGrade Grade);

	/** GameState 가 부른다 */
	void HandlePhaseChanged(EVTMatchPhase NewPhase);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "VT")
	void SetGameplayPhase(EVTMatchPhase NewPhase);

	UFUNCTION(BlueprintPure, Category = "VT")
	EVTMatchPhase GetGameplayPhase() const { return GameplayPhase; }

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> MouseLookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> FlyUpDownAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> ConfirmAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> DropAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> PunchAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> KickAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> GuardAction;

	// Skills: LeftShift dash, E throw, Q grappling hook
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> DashAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> ThrowAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TObjectPtr<UInputAction> HookAction;

	// Emotes on keys 1-4
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Input")
	TArray<TObjectPtr<UInputAction>> EmoteActions;

protected:
	friend class FVTFightInputMappingTest;

	virtual void PostInitializeComponents() override;
	virtual void AcknowledgePossession(APawn* P) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation,
		TSet<FPrimitiveComponentId>& HiddenComponents) override;
	UPROPERTY(EditDefaultsOnly, Category = "VT|Input")
	TMap<EVTMatchPhase, TObjectPtr<UInputMappingContext>> PhaseMappings;

	EVTMatchPhase GameplayPhase = EVTMatchPhase::WaitingForPlayers;
	void RefreshPhase(bool bKeepHeldKeys = false);
	void UpdateInputMode();

	virtual void SetupInputComponent() override;

	/** 마우스 X/Y 매핑에 붙는 감도 배율 (코드로 만든 기본 매핑에만) */
	UPROPERTY(Transient)
	TObjectPtr<UInputModifierScalar> MouseLookScale;

	bool bPauseMenuOpen = false;
	bool bTutorialMenu = false;
	bool bUsingGamepad = false;
	TArray<TWeakObjectPtr<UInputAction>> OnlyActions;
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> OnlyMapping;

	virtual void BeginPlay() override;

	UFUNCTION(Client, Reliable)
	void ClientShowLandingGrade(EVTLandingGrade Grade);

	// towers this player has hit, and when (this machine's clock): their item HP bar shows for a while after each hit
	TMap<TWeakObjectPtr<const AActor>, double> HitTowers;
	double LastTowerHitSent = -1.0e9;
	TWeakObjectPtr<const AActor> LastTowerHitTarget;
	UFUNCTION(Client, Reliable)
	void ClientMarkTowerHit(AActor* Tower);

public:
	void MarkTowerHit(AActor* Tower);
	static constexpr double TowerHPShowSeconds = 5.0;
	bool HasHitTower(const AActor* Tower) const;

protected:

	void ShowLandingGradeLocal(EVTLandingGrade Grade);
	void EnsureWidgets();

	/** 결과 단계 앞부분: 상대 탑이 있던 자리를 보여준다. 순위표가 떠도 뒤에 계속 보인다 */
	UPROPERTY(Transient)
	TObjectPtr<AVTTowerReveal> TowerReveal;
	bool bResultShown = false;
	FTimerHandle ResultTimer;
	void BeginResult();
	void EndResult();
	void ShowResultBoard();

public:
	const AVTTowerReveal* GetTowerReveal() const { return TowerReveal; }
	bool IsResultBoardShown() const { return bResultShown; }
};
