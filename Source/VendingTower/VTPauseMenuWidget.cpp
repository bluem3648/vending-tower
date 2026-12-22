#include "VTPauseMenuWidget.h"

#include "AudioDevice.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/ConfigCacheIni.h"
#include "VTAudio.h"
#include "VTPlayerController.h"
#include "VTSessionSubsystem.h"
#include "VTTutorial.h"
#include "VTWidgetUtils.h"

#define LOCTEXT_NAMESPACE "VTPauseMenu"

using namespace VTCartoon;

// ------------------------------------------------------------------ 저장되는 설정

namespace
{
	const TCHAR* SettingsSection = TEXT("VT.Settings");

	float ReadFloat(const TCHAR* Key, float Default)
	{
		float Value = Default;
		if (GConfig)
		{
			GConfig->GetFloat(SettingsSection, Key, Value, GGameUserSettingsIni);
		}
		return Value;
	}

	void WriteFloat(const TCHAR* Key, float Value)
	{
		if (GConfig)
		{
			GConfig->SetFloat(SettingsSection, Key, Value, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
}

float VTUserSettings::GetMouseSensitivity() { return FMath::Clamp(ReadFloat(TEXT("MouseSensitivity"), 1.f), 0.2f, 3.f); }
void VTUserSettings::SetMouseSensitivity(float Value) { WriteFloat(TEXT("MouseSensitivity"), FMath::Clamp(Value, 0.2f, 3.f)); }
int32 VTUserSettings::GetImpactShake() { return FMath::Clamp(FMath::RoundToInt(ReadFloat(TEXT("ImpactShake"), 2.f)), 0, 2); }
bool VTUserSettings::WasTutorialAsked() { return ReadFloat(TEXT("TutorialAsked"), 0.f) > 0.f; }
void VTUserSettings::SetTutorialAsked() { if (!WasTutorialAsked()) WriteFloat(TEXT("TutorialAsked"), 1.f); }
float VTUserSettings::GetMasterVolume() { return FMath::Clamp(ReadFloat(TEXT("MasterVolume"), 1.f), 0.f, 1.f); }
void VTUserSettings::SetMasterVolume(float Value) { WriteFloat(TEXT("MasterVolume"), FMath::Clamp(Value, 0.f, 1.f)); }
float VTUserSettings::GetMusicVolume() { return FMath::Clamp(ReadFloat(TEXT("MusicVolume"), 1.f), 0.f, 1.f); }
void VTUserSettings::SetMusicVolume(float Value) { WriteFloat(TEXT("MusicVolume"), FMath::Clamp(Value, 0.f, 1.f)); }
float VTUserSettings::GetEffectsVolume() { return FMath::Clamp(ReadFloat(TEXT("EffectsVolume"), 1.f), 0.f, 1.f); }
void VTUserSettings::SetEffectsVolume(float Value) { WriteFloat(TEXT("EffectsVolume"), FMath::Clamp(Value, 0.f, 1.f)); }

FString VTUserSettings::GetLanguage()
{
	FString Language;
	if (!GConfig || !GConfig->GetString(SettingsSection, TEXT("Language"), Language, GGameUserSettingsIni))
	{
		Language = FPlatformMisc::GetDefaultLanguage();
	}
	return Language.StartsWith(TEXT("ko")) ? TEXT("ko") : TEXT("en");
}

void VTUserSettings::SetLanguage(const FString& Language)
{
	if (GConfig)
	{
		GConfig->SetString(SettingsSection, TEXT("Language"), *Language, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	ApplyLanguage();
}

void VTUserSettings::ApplyLanguage()
{
	// 에디터 안에서는 에디터 메뉴의 언어까지 바뀌지 않게 게임 글만 미리 보기로 바꾼다
	if (GIsEditor)
	{
		FTextLocalizationManager::Get().EnableGameLocalizationPreview(GetLanguage());
	}
	else
	{
		FInternationalization::Get().SetCurrentCulture(GetLanguage());
	}
}

void VTUserSettings::ApplyAudio(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	if (FAudioDeviceHandle Audio = World->GetAudioDevice())
	{
		Audio->SetTransientPrimaryVolume(GetMasterVolume());
	}
	if (UVTAudioSubsystem* Sounds = World->GetSubsystem<UVTAudioSubsystem>())
	{
		Sounds->ApplyVolumes();
	}
}

// ------------------------------------------------------------------ 위젯

namespace
{
	const float SensMin = 0.2f;
	const float SensMax = 3.f;

	UTextBlock* LabelOf(UButton* Button)
	{
		return Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
	}

	/** "이름 ........ 조작" 한 줄 */
	UHorizontalBox* SettingRow(UWidgetTree* Tree, const FName Name, const FText& Label, UWidget* Control, UWidget* Extra = nullptr)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), Name);
		USizeBox* LabelBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_LabelBox")));
		LabelBox->SetWidthOverride(198.f);
		UTextBlock* Text = MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Label")), Label, 18, Navy, Navy, 0, TEXT("Bold"), 0.f);
		Text->SetJustification(ETextJustify::Left);
		LabelBox->SetContent(Text);
		UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelBox);
		LabelSlot->SetVerticalAlignment(VAlign_Center);

		UHorizontalBoxSlot* ControlSlot = Row->AddChildToHorizontalBox(Control);
		ControlSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ControlSlot->SetVerticalAlignment(VAlign_Center);

		if (Extra)
		{
			USizeBox* ExtraWrap = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(Name.ToString() + TEXT("_ExtraWrap")));
			ExtraWrap->SetMinDesiredWidth(54.f);
			ExtraWrap->SetContent(Extra);
			UHorizontalBoxSlot* ExtraSlot = Row->AddChildToHorizontalBox(ExtraWrap);
			ExtraSlot->SetVerticalAlignment(VAlign_Center);
			ExtraSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
		return Row;
	}

	USlider* MakeSlider(UWidgetTree* Tree, const FName Name, float Min, float Max, float Step)
	{
		USlider* Slider = Tree->ConstructWidget<USlider>(USlider::StaticClass(), Name);
		Slider->SetMinValue(Min);
		Slider->SetMaxValue(Max);
		Slider->SetStepSize(Step);
		Slider->SetSliderBarColor(Navy);
		Slider->SetSliderHandleColor(Coral);
		Slider->IsFocusable = true;
		Slider->RequiresControllerLock = false;   // 게임패드 왼쪽·오른쪽으로 바로 바꾼다
		return Slider;
	}
}

bool UVTPauseMenuWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	SetIsFocusable(true);
	return true;
}

void UVTPauseMenuWidget::BuildDefaultLayout()
{
	FModalShell Shell = BuildModalShell(
		WidgetTree, TEXT("PauseModal"), 560.f,
		LOCTEXT("PauseSub", "MENU"),
		LOCTEXT("PauseTitle", "잠깐!"),
		Coral, 0.f, true, 0.58f);

	WidgetTree->RootWidget = Shell.Root;
	if (Shell.CloseButton)
	{
		Shell.CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBack);
	}

	Pages = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("Pages"));
	AddRow(Shell.Body, Pages, 0.f);

	UButton* Tmp = nullptr;

	// ---- 0: 일시 정지 화면
	UVerticalBox* Main = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainPage"));
	Pages->AddChild(Main);

	AddRow(Main, MakeCartoonText(WidgetTree, TEXT("PauseHint"), LOCTEXT("PauseHint", "온라인 경기는 멈추지 않아요"), 16, Muted, Navy, 0, TEXT("Regular"), 0.f), 0.f, HAlign_Left);
	AddRow(Main, MakePillButton(WidgetTree, TEXT("ResumeButton"), LOCTEXT("Resume", "계속하기"), Mint, Navy, 24, 60.f, 0.f, Tmp, TEXT("ExtraBold"), 24.f, 26.f, 6.f), 18.f);
	ResumeButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("SettingsButton"), LOCTEXT("Settings", "설정"), Sky, FLinearColor::White, 22, 54.f, 0.f, Tmp, TEXT("Bold"), 24.f, 24.f, 5.f), 12.f);
	SettingsButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("LeaveButton"), LOCTEXT("Leave", "메인 메뉴로 나가기"), Coral, FLinearColor::White, 20, 52.f, 0.f, Tmp, TEXT("Bold"), 24.f, 24.f, 5.f), 12.f);
	LeaveButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("QuitButton"), LOCTEXT("Quit", "게임 종료"), Paper, Navy, 19, 50.f, 0.f, Tmp, TEXT("Bold"), 24.f, 24.f, 5.f), 12.f);
	QuitButton = Tmp;

	// ---- 1: 설정 화면
	UVerticalBox* Settings = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsPage"));
	Pages->AddChild(Settings);

	UBorder* SettingsCard = MakeCard(WidgetTree, TEXT("SettingsCard"), Paper, 22.f, 3.5f, FMargin(22.f, 18.f));
	UVerticalBox* SettingsList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsList"));
	SettingsCard->SetContent(SettingsList);

	// 언어 이름은 어느 언어에서도 알아볼 수 있게 둘 다 적는다
	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("LanguageRow"), INVTEXT("언어 / Language"),
		MakePillButton(WidgetTree, TEXT("LanguageButton"), FText::GetEmpty(), CreamSoft, Navy, 17, 46.f, 0.f, Tmp, TEXT("Bold"), 14.f, 16.f, 4.f)), 0.f);
	LanguageButton = Tmp;
	LanguageText = LabelOf(Tmp);

	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("WindowRow"), LOCTEXT("WindowMode", "화면 모드"),
		MakePillButton(WidgetTree, TEXT("WindowModeButton"), FText::GetEmpty(), CreamSoft, Navy, 17, 46.f, 0.f, Tmp, TEXT("Bold"), 14.f, 16.f, 4.f)), 12.f);
	WindowModeButton = Tmp;
	WindowModeText = LabelOf(Tmp);

	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("QualityRow"), LOCTEXT("Quality", "그래픽 품질"),
		MakePillButton(WidgetTree, TEXT("QualityButton"), FText::GetEmpty(), CreamSoft, Navy, 17, 46.f, 0.f, Tmp, TEXT("Bold"), 14.f, 16.f, 4.f)), 12.f);
	QualityButton = Tmp;
	QualityText = LabelOf(Tmp);

	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("ImpactShakeRow"), LOCTEXT("ImpactShake", "타격 반동"),
		MakePillButton(WidgetTree, TEXT("ImpactShakeButton"), FText::GetEmpty(), CreamSoft, Navy, 17, 46.f, 0.f, Tmp, TEXT("Bold"), 14.f, 16.f, 4.f)), 12.f);
	ImpactShakeButton = Tmp;
	ImpactShakeText = LabelOf(Tmp);

	SensitivitySlider = MakeSlider(WidgetTree, TEXT("SensitivitySlider"), SensMin, SensMax, 0.1f);
	SensitivityText = MakeCartoonText(WidgetTree, TEXT("SensitivityValue"), FText::GetEmpty(), 17, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	SensitivityText->SetJustification(ETextJustify::Right);
	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("SensRow"), LOCTEXT("Sensitivity", "시점 감도"), SensitivitySlider, SensitivityText), 18.f);

	VolumeSlider = MakeSlider(WidgetTree, TEXT("VolumeSlider"), 0.f, 1.f, 0.05f);
	VolumeText = MakeCartoonText(WidgetTree, TEXT("VolumeValue"), FText::GetEmpty(), 17, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	VolumeText->SetJustification(ETextJustify::Right);
	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("VolumeRow"), LOCTEXT("MasterVolume", "전체 소리"), VolumeSlider, VolumeText), 16.f);

	MusicSlider = MakeSlider(WidgetTree, TEXT("MusicSlider"), 0.f, 1.f, 0.05f);
	MusicText = MakeCartoonText(WidgetTree, TEXT("MusicValue"), FText::GetEmpty(), 17, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	MusicText->SetJustification(ETextJustify::Right);
	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("MusicRow"), LOCTEXT("MusicVolume", "배경음악"), MusicSlider, MusicText), 16.f);

	EffectsSlider = MakeSlider(WidgetTree, TEXT("EffectsSlider"), 0.f, 1.f, 0.05f);
	EffectsText = MakeCartoonText(WidgetTree, TEXT("EffectsValue"), FText::GetEmpty(), 17, Navy, Navy, 0, TEXT("ExtraBold"), 0.f);
	EffectsText->SetJustification(ETextJustify::Right);
	AddRow(SettingsList, SettingRow(WidgetTree, TEXT("EffectsRow"), LOCTEXT("EffectsVolume", "효과음"), EffectsSlider, EffectsText), 16.f);

	AddRow(Settings, SettingsCard, 0.f);
	AddRow(Settings, MakePillButton(WidgetTree, TEXT("BackButton"), LOCTEXT("Back", "뒤로"), Navy, FLinearColor::White, 22, 54.f, 0.f, Tmp, TEXT("ExtraBold"), 24.f, 24.f, 5.f), 18.f);
	BackButton = Tmp;
}

void UVTPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)     { ResumeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResume); ResumeButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (SettingsButton)   { SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleOpenSettings); SettingsButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (LeaveButton)      { LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeave); LeaveButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (QuitButton)       { QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuit); QuitButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (BackButton)       { BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBack); BackButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (WindowModeButton) { WindowModeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleWindowMode); WindowModeButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (QualityButton)    { QualityButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuality); QualityButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (LanguageButton)   { LanguageButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLanguage); LanguageButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered); }
	if (ImpactShakeButton)
	{
		ImpactShakeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleImpactShake);
		ImpactShakeButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleButtonHovered);
	}
	if (SensitivitySlider)
	{
		SensitivitySlider->SetValue(VTUserSettings::GetMouseSensitivity());
		SensitivitySlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::HandleSensitivity);
	}
	if (VolumeSlider)
	{
		VolumeSlider->SetValue(VTUserSettings::GetMasterVolume());
		VolumeSlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::HandleVolume);
	}
	if (MusicSlider)
	{
		MusicSlider->SetValue(VTUserSettings::GetMusicVolume());
		MusicSlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::HandleMusicVolume);
	}
	if (EffectsSlider)
	{
		EffectsSlider->SetValue(VTUserSettings::GetEffectsVolume());
		EffectsSlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::HandleEffectsVolume);
	}

	if (AVTTutorial::Get(GetWorld()))
	{
		if (UTextBlock* Text = LabelOf(LeaveButton)) Text->SetText(LOCTEXT("SkipTutorial", "튜토리얼 건너뛰기"));
		if (UTextBlock* Text = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("PauseHint")))) Text->SetText(LOCTEXT("PausedHint", "게임이 멈춰 있어요"));
	}
	RefreshSettingTexts();
	ShowPage(bSettingsOnly ? 1 : 0);
}

void UVTPauseMenuWidget::SetSettingsOnly(bool bInSettingsOnly)
{
	bSettingsOnly = bInSettingsOnly;
	ShowPage(bSettingsOnly ? 1 : 0);
}

void UVTPauseMenuWidget::ShowPage(int32 Page)
{
	if (Pages)
	{
		Pages->SetActiveWidgetIndex(Page);
	}
	if (WidgetTree)
	{
		if (UTextBlock* Title = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("PauseModal_Title"))))
		{
			Title->SetText(Page == 0 ? LOCTEXT("PauseTitle", "잠깐!") : LOCTEXT("SettingsTitle", "설정"));
		}
		if (UTextBlock* Sub = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("PauseModal_SubBadge_Text"))))
		{
			Sub->SetText(Page == 0 ? LOCTEXT("PauseSub", "MENU") : LOCTEXT("SettingsSub", "SETTINGS"));
		}
		if (UBorder* SubBadge = Cast<UBorder>(WidgetTree->FindWidget(TEXT("PauseModal_SubBadge"))))
		{
			SubBadge->SetBrush(PillBox(Page == 0 ? Coral : Sky, Navy, 2.5f));
		}
	}
	if (UButton* First = Page == 0 ? ResumeButton.Get() : LanguageButton.Get())
	{
		First->SetKeyboardFocus();
	}
}

FReply UVTPauseMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
	{
		HandleBack();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UVTPauseMenuWidget::CloseMenu()
{
	if (AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer()); PC && PC->PauseMenu == this)
	{
		PC->ClosePauseMenu();
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.70f);
	RemoveFromParent();
	OnClosed.Broadcast();
}

void UVTPauseMenuWidget::HandleButtonHovered()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.45f, FMath::FRandRange(0.96f, 1.04f));
}

void UVTPauseMenuWidget::HandleResume()
{
	CloseMenu();
}

void UVTPauseMenuWidget::HandleOpenSettings()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	RefreshSettingTexts();
	ShowPage(1);
}

void UVTPauseMenuWidget::HandleBack()
{
	if (!bSettingsOnly && Pages && Pages->GetActiveWidgetIndex() == 1)
	{
		VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.72f);
		ShowPage(0);
		return;
	}
	CloseMenu();
}

void UVTPauseMenuWidget::HandleLeave()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	if (LeaveButton) LeaveButton->SetIsEnabled(false);
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->LeaveMatch();
		}
	}
}

void UVTPauseMenuWidget::HandleQuit()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UVTPauseMenuWidget::HandleWindowMode()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Settings)
	{
		return;
	}
	// 창 → 테두리 없는 전체 화면 → 전체 화면 → 창
	EWindowMode::Type Next = EWindowMode::Windowed;
	switch (Settings->GetFullscreenMode())
	{
	case EWindowMode::Windowed:           Next = EWindowMode::WindowedFullscreen; break;
	case EWindowMode::WindowedFullscreen: Next = EWindowMode::Fullscreen; break;
	default:                              Next = EWindowMode::Windowed; break;
	}
	Settings->SetFullscreenMode(Next);
	Settings->SetScreenResolution(Next == EWindowMode::Windowed ? FIntPoint(1280, 720) : Settings->GetDesktopResolution());
	Settings->ApplySettings(false);
	Settings->SaveSettings();
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::HandleQuality()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Settings)
	{
		return;
	}
	const int32 Current = Settings->GetOverallScalabilityLevel();
	Settings->SetOverallScalabilityLevel(Current < 0 ? 2 : (Current + 1) % 4);
	Settings->ApplySettings(false);
	Settings->SaveSettings();
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::HandleSensitivity(float Value)
{
	VTUserSettings::SetMouseSensitivity(Value);
	if (AVTPlayerController* PC = Cast<AVTPlayerController>(GetOwningPlayer()))
	{
		PC->ApplyMouseSensitivity();
	}
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::HandleVolume(float Value)
{
	VTUserSettings::SetMasterVolume(Value);
	VTUserSettings::ApplyAudio(this);
	RefreshSettingTexts();
	PlayVolumeTick(Value);
}

void UVTPauseMenuWidget::HandleMusicVolume(float Value)
{
	VTUserSettings::SetMusicVolume(Value);   // 지금 나오는 음악이 바로 커지고 작아진다
	VTUserSettings::ApplyAudio(this);
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::HandleEffectsVolume(float Value)
{
	VTUserSettings::SetEffectsVolume(Value);
	VTUserSettings::ApplyAudio(this);
	RefreshSettingTexts();
	PlayVolumeTick(Value);
}

void UVTPauseMenuWidget::PlayVolumeTick(float Value)
{
	if (const UWorld* World = GetWorld())
	{
		const double Now = World->GetRealTimeSeconds();
		if (Now - LastVolumeTickTime >= 0.08)
		{
			LastVolumeTickTime = Now;
			VTAudio::Play2D(this, TEXT("SFX_VT_UI_Hover"), 0.55f, 0.9f + 0.3f * FMath::Clamp(Value, 0.f, 1.f));
		}
	}
}

void UVTPauseMenuWidget::HandleImpactShake()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	WriteFloat(TEXT("ImpactShake"), (VTUserSettings::GetImpactShake() + 2) % 3);
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::HandleLanguage()
{
	VTAudio::Play2D(this, TEXT("SFX_VT_UI_Click"), 0.75f);
	VTUserSettings::SetLanguage(VTUserSettings::GetLanguage() == TEXT("ko") ? TEXT("en") : TEXT("ko"));
	RefreshSettingTexts();
}

void UVTPauseMenuWidget::RefreshSettingTexts()
{
	if (LanguageText)
	{
		LanguageText->SetText(VTUserSettings::GetLanguage() == TEXT("ko") ? INVTEXT("한국어") : INVTEXT("English"));
	}
	if (ImpactShakeText)
	{
		const FText Levels[] = { LOCTEXT("ShakeOff", "끄기"), LOCTEXT("ShakeLow", "약하게"), LOCTEXT("ShakeNormal", "기본") };
		ImpactShakeText->SetText(Levels[VTUserSettings::GetImpactShake()]);
	}
	if (const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		if (WindowModeText)
		{
			switch (Settings->GetFullscreenMode())
			{
			case EWindowMode::Fullscreen:         WindowModeText->SetText(LOCTEXT("Full", "전체 화면")); break;
			case EWindowMode::WindowedFullscreen: WindowModeText->SetText(LOCTEXT("Borderless", "테두리 없는 전체")); break;
			default:                              WindowModeText->SetText(LOCTEXT("Windowed", "창 모드")); break;
			}
		}
		if (QualityText)
		{
			const FText Names[] = { LOCTEXT("Low", "낮음"), LOCTEXT("Mid", "보통"), LOCTEXT("High", "높음"), LOCTEXT("Epic", "최고") };
			const int32 Level = Settings->GetOverallScalabilityLevel();
			QualityText->SetText(Level >= 0 && Level < 4 ? Names[Level] : LOCTEXT("Custom", "사용자 지정"));
		}
	}
	if (SensitivityText)
	{
		SensitivityText->SetText(FText::AsNumber(VTUserSettings::GetMouseSensitivity(), &FNumberFormattingOptions().SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1)));
	}
	const auto SetPercent = [](UTextBlock* Text, float Value)
	{
		if (Text) Text->SetText(FText::Format(LOCTEXT("Percent", "{0}%"), FText::AsNumber(FMath::RoundToInt(Value * 100.f))));
	};
	SetPercent(VolumeText, VTUserSettings::GetMasterVolume());
	SetPercent(MusicText, VTUserSettings::GetMusicVolume());
	SetPercent(EffectsText, VTUserSettings::GetEffectsVolume());
}

#undef LOCTEXT_NAMESPACE
