#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTSessionSubsystem.h"
#include "VTMainMenuWidget.generated.h"

class UButton;
class UComboBoxString;
class UTextBlock;

/**
 * 메인 메뉴: 방 만들기 / 방 찾기 / 참가 / 나가기.
 * 블루프린트 자식: WBP_VT_MainMenu. 꾸미는 방법은 WBP_VT_HUD 와 같다.
 */
UCLASS()
class VENDINGTOWER_API UVTMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void BuildDefaultLayout();
	UVTSessionSubsystem* GetSessions() const;
	void SetStatus(const FText& Text);
	void SetBusy(bool bBusy);

	UFUNCTION() void HandleCreateClicked();
	UFUNCTION() void HandleFindClicked();
	UFUNCTION() void HandleJoinClicked();
	UFUNCTION() void HandleQuitClicked();
	UFUNCTION() void HandleSettingsClicked();
	void HandleSettingsClosed();
	UFUNCTION() void HandleMatchesFound(const TArray<FVTMatchInfo>& Matches);
	UFUNCTION() void HandleSessionFailed(const FString& Reason);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> CreateButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> FindButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> JoinButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> SettingsButton;

	/** 설정 창 (ESC 메뉴의 설정 화면을 재사용) */
	UPROPERTY(Transient)
	TObjectPtr<class UVTPauseMenuWidget> SettingsMenu;

	/** 찾은 방 목록 */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UComboBoxString> MatchList;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> StatusText;

	/** MatchList 줄 번호 → JoinMatch Index */
	TArray<int32> MatchIndices;

	/** 출렁이는 제목 글자 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> TitleLetters;
	TArray<float> TitleBaseAngles;
	float WobbleTime = 0.f;
};
