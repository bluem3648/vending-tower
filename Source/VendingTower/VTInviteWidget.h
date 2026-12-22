#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTCreateRoomWidget.h"
#include "VTSessionSubsystem.h"
#include "VTInviteWidget.generated.h"

class UButton;
class UScrollBox;
class UTextBlock;

/** 친구 한 줄의 "초대" 버튼을 줄 번호와 함께 전달하는 작은 도우미 */
UCLASS()
class VENDINGTOWER_API UVTFriendRowProxy : public UObject
{
	GENERATED_BODY()

public:
	int32 RowIndex = INDEX_NONE;
	TWeakObjectPtr<class UVTInviteWidget> Owner;

	UFUNCTION()
	void HandleClicked();
};

/** 대기실에서 여는 창: 지금 접속 중인 Steam 친구 목록과 초대 버튼 */
UCLASS()
class VENDINGTOWER_API UVTInviteWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** 창을 열 때마다 목록을 새로 읽는다 */
	void PrepareForOpen();
	void ShowFriends(const TArray<FVTFriendInfo>& Friends);
	void CloseWindow();
	void InviteRow(int32 RowIndex);

	FVTOnModalClosed OnClosed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UVTSessionSubsystem* GetSessions() const;
	void ShowMessage(const FText& Text);

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleRefreshClicked();

	UPROPERTY(Transient) TObjectPtr<UScrollBox> List;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Message;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;
	UPROPERTY(Transient) TObjectPtr<UButton> DoneButton;
	UPROPERTY(Transient) TObjectPtr<UButton> RefreshButton;
	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> InviteButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UVTFriendRowProxy>> Proxies;

	FDelegateHandle FriendsHandle;
	/** 목록을 다시 그려도 위젯 이름이 겹치지 않게 */
	int32 Generation = 0;
};
