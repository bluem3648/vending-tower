#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTRoomWidget.generated.h"

class UBorder;
class UButton;
class USizeBox;
class UTextBlock;
class UVTInviteWidget;
class UVTPauseMenuWidget;

/**
 * 방 대기실 UI.
 * 방을 만들거나 참가한 직후, 그리고 게임이 끝나고 방으로 복귀했을 때 표시된다.
 */
UCLASS()
class VENDINGTOWER_API UVTRoomWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** 대기실 정보를 지금 GameState/PlayerState 기준으로 갱신 */
	UFUNCTION(BlueprintCallable, Category = "VT|UI")
	void RefreshRoom();

	/** 대기실을 떠날 때 열려 있던 설정·친구 초대 창을 함께 닫는다 */
	void CloseSettingsMenu();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildDefaultLayout();
	void HandleSettingsClosed();

	UFUNCTION() void HandlePrimaryAction();
	UFUNCTION() void HandleSettingsClicked();
	UFUNCTION() void HandleLeaveClicked();
	UFUNCTION() void HandleInviteClicked();
	UFUNCTION() void HandleButtonHovered();
	UFUNCTION() void HandleExploreDown() { StepTime(0, false); }
	UFUNCTION() void HandleExploreUp()   { StepTime(0, true); }
	UFUNCTION() void HandleStackDown()   { StepTime(1, false); }
	UFUNCTION() void HandleStackUp()     { StepTime(1, true); }
	UFUNCTION() void HandleFightDown()   { StepTime(2, false); }
	UFUNCTION() void HandleFightUp()     { StepTime(2, true); }
	UFUNCTION() void HandleRoundsDown()  { StepTime(3, false); }
	UFUNCTION() void HandleRoundsUp()    { StepTime(3, true); }
	/** 방장이 단계 시간이나 판 수(3)를 한 칸 바꾼다 */
	void StepTime(int32 Which, bool bUp);

	struct FSlotWidgets
	{
		UBorder* Card = nullptr;
		UBorder* TeamBadge = nullptr;
		UTextBlock* TeamText = nullptr;
		UTextBlock* MeBadgeText = nullptr;
		UBorder* MeBadge = nullptr;
		UTextBlock* NameText = nullptr;
		UTextBlock* SubText = nullptr;
		UBorder* StatusBadge = nullptr;
		UTextBlock* StatusText = nullptr;
	};

	FSlotWidgets BuildPlayerSlot(const FName Prefix, const FText& TeamLabel, const FLinearColor& AccentColor, const FLinearColor& TeamTextColor = FLinearColor::White);
	void UpdatePlayerSlot(FSlotWidgets& SlotWidgets, const class AVTPlayerState* PS, bool bIsMe, bool bIsHostSlot, const FLinearColor& AccentColor);

	UPROPERTY(Transient) TObjectPtr<USizeBox> ModalCardSize;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RoomTitleText;
	UPROPERTY(Transient) TObjectPtr<UBorder> NetworkBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NetworkBadgeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ModeBadgeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SpeedBadgeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MapBadgeText;
	UPROPERTY(Transient) TObjectPtr<UBorder> MapBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountBadgeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TimeTexts[4];
	UPROPERTY(Transient) TObjectPtr<UButton> TimeDownButtons[4];
	UPROPERTY(Transient) TObjectPtr<UButton> TimeUpButtons[4];
	UPROPERTY(Transient) TObjectPtr<UWidget> TimeButtonWraps[8];
	/** 판 수 칸. 혼자 연습하는 방에서는 숨긴다 */
	UPROPERTY(Transient) TObjectPtr<UWidget> RoundsColumn;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;
	UPROPERTY(Transient) TObjectPtr<UButton> LeaveButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SettingsButton;
	UPROPERTY(Transient) TObjectPtr<UButton> PrimaryButton;
	/** Steam 방에 빈 자리가 있을 때만 보인다 */
	UPROPERTY(Transient) TObjectPtr<UButton> InviteButton;
	UPROPERTY(Transient) TObjectPtr<UWidget> InviteWrap;
	UPROPERTY(Transient) TObjectPtr<UVTInviteWidget> InviteWindow;
	UPROPERTY(Transient) TObjectPtr<UWidget> SecondSlotContainer;
	UPROPERTY(Transient) TObjectPtr<UWidget> ThirdSlotContainer;
	UPROPERTY(Transient) TObjectPtr<UWidget> VsBadge12Container;
	UPROPERTY(Transient) TObjectPtr<UWidget> VsBadge23Container;
	UPROPERTY(Transient) TObjectPtr<UVTPauseMenuWidget> SettingsMenu;

	FSlotWidgets Slot1;
	FSlotWidgets Slot2;
	FSlotWidgets Slot3;
	FTimerHandle RefreshTimer;
	int32 DotPhase = 0;
	int32 LastPlayerCount = -1;
};
