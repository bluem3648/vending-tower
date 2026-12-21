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
	UPROPERTY(Transient) TObjectPtr<UButton> NormalSpeedButton;
	UPROPERTY(Transient) TObjectPtr<UButton> QuickSpeedButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NetworkBadgeText;
	UPROPERTY(Transient) TObjectPtr<UBorder> NetworkBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SummaryPlayersText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SummaryTimeText;
	UPROPERTY(Transient) TObjectPtr<UBorder> StatusBanner;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;

	int32 SelectedMaxPlayers = 2;
	bool bQuickMatch = false;
	bool bBusy = false;
	static constexpr int32 MaxRoomNameLength = 24;
};
