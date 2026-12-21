#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTCreateRoomWidget.h"
#include "VTSessionSubsystem.h"
#include "VTFindRoomWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;

/** 방 찾기 목록 한 줄 버튼 클릭을 행 번호와 함께 전달하는 작은 도우미 */
UCLASS()
class VENDINGTOWER_API UVTRoomRowProxy : public UObject
{
	GENERATED_BODY()

public:
	int32 RowIndex = INDEX_NONE;
	TWeakObjectPtr<class UVTFindRoomWidget> Owner;

	UFUNCTION()
	void HandleClicked();
};

/**
 * 방 찾기 팝업 창.
 * 메인 메뉴의 "방 찾기" 버튼을 누르면 별도 창으로 뜨고 자동으로 방 목록을 검색한다.
 */
UCLASS()
class VENDINGTOWER_API UVTFindRoomWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** 창을 열 때 검색을 시작하고 UI 를 초기화 */
	void PrepareForOpen();

	/** 외부/테스트에서 방 목록을 직접 그려볼 때도 사용 */
	void PopulateRooms(const TArray<FVTMatchInfo>& Matches);

	void CloseWindow();
	void SelectRow(int32 RowIndex);

	FVTOnModalClosed OnClosed;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	void BuildDefaultLayout();
	UVTSessionSubsystem* GetSessions() const;
	void RefreshSelectionVisuals();
	void ShowEmptyState(const FText& Headline, const FText& Detail);
	void SetStatus(const FText& Text, bool bIsError = false);
	void SetBusy(bool bInBusy, bool bSearching = false);
	bool IsRowJoinable(int32 RowIndex) const;

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleRefreshClicked();
	UFUNCTION() void HandleJoinClicked();
	UFUNCTION() void HandleMatchesFound(const TArray<FVTMatchInfo>& Matches);
	UFUNCTION() void HandleSessionFailed(const FString& Reason);
	UFUNCTION() void HandleButtonHovered();

	UPROPERTY(Transient) TObjectPtr<UBorder> NetworkBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NetworkBadgeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountBadgeText;
	UPROPERTY(Transient) TObjectPtr<UButton> RefreshButton;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> RoomListScroll;
	UPROPERTY(Transient) TObjectPtr<UBorder> EmptyStateBox;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EmptyHeadlineText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EmptyDetailText;
	UPROPERTY(Transient) TObjectPtr<UBorder> StatusBanner;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
	UPROPERTY(Transient) TObjectPtr<UButton> JoinButton;

	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> RowButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UVTRoomRowProxy>> RowProxies;
	TArray<FVTMatchInfo> CurrentMatches;

	int32 SelectedRow = INDEX_NONE;
	double LastClickTime = 0.0;
	int32 LastClickedRow = INDEX_NONE;
	bool bBusy = false;
};
