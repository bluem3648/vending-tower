#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTSessionSubsystem.h"
#include "VTCreateRoomWidget.generated.h"

class UBorder;
class UButton;
class UEditableTextBox;
class UTextBlock;

DECLARE_MULTICAST_DELEGATE(FVTOnModalClosed);

/**
 * 방 만들기 팝업 창.
 * 메인 메뉴의 "방 만들기" 버튼을 누르면 별도 창으로 뜬다.
 */
UCLASS()
class VENDINGTOWER_API UVTCreateRoomWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** 창을 열 때마다 기본값/네트워크 상태를 새로 맞춘다 */
	void PrepareForOpen();

	/** 창을 닫고 부모에게 알린다 */
	void CloseWindow();

	FVTOnModalClosed OnClosed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	void BuildDefaultLayout();
	UVTSessionSubsystem* GetSessions() const;
	void RefreshOptionVisuals();
	void SetStatus(const FText& Text, bool bIsError = false);
	void SetBusy(bool bInBusy);

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleCreateClicked();
	UFUNCTION() void HandleTrioClicked();
	UFUNCTION() void HandleDuoClicked();
	UFUNCTION() void HandleSoloClicked();
	UFUNCTION() void HandlePracticeClicked();
	UFUNCTION() void HandleOneBotClicked();
	UFUNCTION() void HandleTwoBotsClicked();
	UFUNCTION() void HandleEasyClicked();
	UFUNCTION() void HandleMediumClicked();
	UFUNCTION() void HandleHardClicked();
	UFUNCTION() void HandlePrevMapClicked();
	UFUNCTION() void HandleNextMapClicked();
	/** 맵을 한 칸 넘긴다. 마지막 맵 다음은 랜덤, 그다음은 다시 첫 맵 */
	void StepArena(int32 Direction);
	UWidget* BuildMapPicker();
	void SelectBots(int32 Count);
	void SelectLevel(EVTBotLevel Level);
	UFUNCTION() void HandleNormalSpeedClicked();
	UFUNCTION() void HandleQuickSpeedClicked();
	UFUNCTION() void HandleRoomNameChanged(const FText& NewText);
	UFUNCTION() void HandleRoomNameCommitted(const FText& Text, ETextCommit::Type CommitMethod);
	UFUNCTION() void HandleMatchCreated();
	UFUNCTION() void HandleSessionFailed(const FString& Reason);
	UFUNCTION() void HandleButtonHovered();

	UPROPERTY(Transient) TObjectPtr<UEditableTextBox> RoomNameInput;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CharCountText;
	UPROPERTY(Transient) TObjectPtr<UButton> TrioButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DuoButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SoloButton;
	/** 혼자를 골랐을 때만 보이는 칸: 상대(연습·AI 1명·AI 2명)와 AI 난이도 */
	UPROPERTY(Transient) TObjectPtr<UWidget> SoloOptions;
	UPROPERTY(Transient) TObjectPtr<UWidget> LevelOptions;
	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> BotButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> LevelButtons;
	UPROPERTY(Transient) TObjectPtr<UButton> PrevMapButton;
	UPROPERTY(Transient) TObjectPtr<UButton> NextMapButton;
	UPROPERTY(Transient) TObjectPtr<UBorder> MapPicture;
	/** 랜덤일 때 사진 대신 보이는 물음표 */
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MapQuestion;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MapNameText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MapCountText;
	UPROPERTY(Transient) TObjectPtr<UButton> NormalSpeedButton;
	UPROPERTY(Transient) TObjectPtr<UButton> QuickSpeedButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NetworkBadgeText;
	UPROPERTY(Transient) TObjectPtr<UBorder> NetworkBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SummaryPlayersText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SummaryTimeText;
	/** 상태 메시지가 보이는 동안 자리를 내준다 (혼자 + AI 는 창이 화면 높이에 거의 찬다) */
	UPROPERTY(Transient) TObjectPtr<UBorder> SummaryBar;
	UPROPERTY(Transient) TObjectPtr<UBorder> StatusBanner;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;

	int32 SelectedMaxPlayers = 2;
	/** UVTSessionSubsystem::GetArenas 의 번호. 맵 수와 같으면 랜덤 */
	int32 SelectedArena = 0;
	int32 SelectedBots = 1;
	EVTBotLevel SelectedLevel = EVTBotLevel::Normal;
	bool bQuickMatch = false;
	bool bBusy = false;
	static constexpr int32 MaxRoomNameLength = 24;
};
