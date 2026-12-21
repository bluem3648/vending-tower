#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTPauseMenuWidget.generated.h"

class UButton;
class USlider;
class UTextBlock;
class UWidgetSwitcher;

/** 이 기기에만 저장되는 설정 (Saved/Config/.../GameUserSettings.ini 의 [VT.Settings]) */
namespace VTUserSettings
{
	float GetMouseSensitivity();
	void SetMouseSensitivity(float Value);
	float GetMasterVolume();
	int32 GetImpactShake();
	void SetMasterVolume(float Value);
	/** 저장된 소리 크기를 이 월드의 오디오에 적용한다. 메뉴·매치 시작 때 부른다 */
	void ApplyAudio(const UObject* WorldContext);
}

DECLARE_MULTICAST_DELEGATE(FVTOnMenuClosed);

/**
 * ESC 메뉴: 계속하기 / 설정 / 메인 메뉴로 나가기 / 게임 종료.
 * 설정 화면: 화면 모드, 그래픽 품질, 타격 반동, 마우스 감도, 소리 크기, 뒤로.
 * 매치는 멈추지 않는다 (온라인 1:1). 메뉴가 열려 있는 동안 캐릭터 입력만 막힌다.
 * 메인 메뉴의 "설정" 버튼은 bSettingsOnly 로 설정 화면만 연다.
 */
UCLASS()
class VENDINGTOWER_API UVTPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** true 면 설정 화면만 보이고 "뒤로"가 메뉴를 닫는다 (메인 메뉴에서 열 때) */
	void SetSettingsOnly(bool bInSettingsOnly);

	/** 닫기: 매치 중이면 컨트롤러가 입력을 돌려받고, 아니면 스스로 사라진다 */
	void CloseMenu();

	FVTOnMenuClosed OnClosed;

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	void BuildDefaultLayout();
	void ShowPage(int32 Page);
	void RefreshSettingTexts();

	UFUNCTION() void HandleResume();
	UFUNCTION() void HandleOpenSettings();
	UFUNCTION() void HandleLeave();
	UFUNCTION() void HandleQuit();
	UFUNCTION() void HandleBack();
	UFUNCTION() void HandleWindowMode();
	UFUNCTION() void HandleQuality();
	UFUNCTION() void HandleImpactShake();
	UFUNCTION() void HandleSensitivity(float Value);
	UFUNCTION() void HandleVolume(float Value);
	UFUNCTION() void HandleButtonHovered();

	UPROPERTY(Transient) TObjectPtr<UWidgetSwitcher> Pages;
	UPROPERTY(Transient) TObjectPtr<UButton> ResumeButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SettingsButton;
	UPROPERTY(Transient) TObjectPtr<UButton> LeaveButton;
	UPROPERTY(Transient) TObjectPtr<UButton> QuitButton;
	UPROPERTY(Transient) TObjectPtr<UButton> BackButton;
	UPROPERTY(Transient) TObjectPtr<UButton> WindowModeButton;
	UPROPERTY(Transient) TObjectPtr<UButton> QualityButton;
	UPROPERTY(Transient) TObjectPtr<UButton> ImpactShakeButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ImpactShakeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> WindowModeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QualityText;
	UPROPERTY(Transient) TObjectPtr<USlider> SensitivitySlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SensitivityText;
	UPROPERTY(Transient) TObjectPtr<USlider> VolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VolumeText;

	bool bSettingsOnly = false;
	double LastVolumeTickTime = -1.0;
};
