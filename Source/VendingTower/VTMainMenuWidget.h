#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTMainMenuWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class UVTCreateRoomWidget;
class UVTFindRoomWidget;
class UVTPauseMenuWidget;

/**
 * 메인 메뉴: 방 만들기 창 / 방 찾기 창 / 설정 / 게임 종료.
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
	class UVTSessionSubsystem* GetSessions() const;
	void SetStatus(const FText& Text, bool bOnline);

	UFUNCTION() void HandleCreateClicked();
	UFUNCTION() void HandleFindClicked();
	UFUNCTION() void HandleSettingsClicked();
	UFUNCTION() void HandleQuitClicked();
	UFUNCTION() void HandleButtonHovered();

	void HandleModalClosed();

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> CreateButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> FindButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "VT|UI")
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> StatusDot;

	/** 방 만들기 팝업 창 */
	UPROPERTY(Transient)
	TObjectPtr<UVTCreateRoomWidget> CreateRoomWindow;

	/** 방 찾기 팝업 창 */
	UPROPERTY(Transient)
	TObjectPtr<UVTFindRoomWidget> FindRoomWindow;

	/** 설정 창 (ESC 메뉴의 설정 화면을 재사용) */
	UPROPERTY(Transient)
	TObjectPtr<UVTPauseMenuWidget> SettingsMenu;

	/** 출렁이는 제목 글자 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> TitleLetters;
	TArray<float> TitleBaseAngles;
	float WobbleTime = 0.f;
};
