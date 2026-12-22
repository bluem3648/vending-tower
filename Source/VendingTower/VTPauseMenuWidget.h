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
	/** 처음 켰을 때 튜토리얼을 권했거나 이미 해 봤는지 */
	bool WasTutorialAsked();
	void SetTutorialAsked();
	/** 화면 언어: "ko" 또는 "en". 고른 적이 없으면 윈도우 언어를 따른다 */
	FString GetLanguage();
	void SetLanguage(const FString& Language);
	/** 저장된 언어로 화면 글을 바꾼다. 떠 있는 화면도 바로 바뀐다 */
	void ApplyLanguage();
	void SetMasterVolume(float Value);
	/** 전체 소리 크기 안에서 배경음악과 효과음(주변 소리 포함)을 따로 줄인다. 0~1 */
	float GetMusicVolume();
	void SetMusicVolume(float Value);
	float GetEffectsVolume();
	void SetEffectsVolume(float Value);
	/** 저장된 소리 크기를 이 월드의 오디오에 적용한다. 메뉴·매치 시작 때 부른다 */
	void ApplyAudio(const UObject* WorldContext);
}

DECLARE_MULTICAST_DELEGATE(FVTOnMenuClosed);

/**
 * ESC 메뉴: 계속하기 / 설정 / 메인 메뉴로 나가기 / 게임 종료.
 * 설정 화면: 언어, 화면 모드, 그래픽 품질, 타격 반동, 마우스 감도, 전체 소리, 배경음악, 효과음, 뒤로.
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
	UFUNCTION() void HandleLanguage();
	UFUNCTION() void HandleSensitivity(float Value);
	UFUNCTION() void HandleVolume(float Value);
	UFUNCTION() void HandleMusicVolume(float Value);
	UFUNCTION() void HandleEffectsVolume(float Value);
	/** 소리 막대를 움직일 때 들려주는 짧은 소리 */
	void PlayVolumeTick(float Value);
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
	UPROPERTY(Transient) TObjectPtr<UButton> LanguageButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LanguageText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> WindowModeText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QualityText;
	UPROPERTY(Transient) TObjectPtr<USlider> SensitivitySlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SensitivityText;
	UPROPERTY(Transient) TObjectPtr<USlider> VolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VolumeText;
	UPROPERTY(Transient) TObjectPtr<USlider> MusicSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MusicText;
	UPROPERTY(Transient) TObjectPtr<USlider> EffectsSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EffectsText;

	bool bSettingsOnly = false;
	double LastVolumeTickTime = -1.0;
};
