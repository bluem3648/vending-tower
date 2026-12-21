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
#include "Misc/ConfigCacheIni.h"
#include "VTPlayerController.h"
#include "VTSessionSubsystem.h"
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
float VTUserSettings::GetMasterVolume() { return FMath::Clamp(ReadFloat(TEXT("MasterVolume"), 1.f), 0.f, 1.f); }
void VTUserSettings::SetMasterVolume(float Value) { WriteFloat(TEXT("MasterVolume"), FMath::Clamp(Value, 0.f, 1.f)); }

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
		LabelBox->SetWidthOverride(150.f);
		UTextBlock* Text = MakeCartoonText(Tree, *(Name.ToString() + TEXT("_Label")), Label, 22, Navy, Navy, 0);
		Text->SetJustification(ETextJustify::Left);
		LabelBox->SetContent(Text);
		UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelBox);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* ControlSlot = Row->AddChildToHorizontalBox(Control);
		ControlSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ControlSlot->SetVerticalAlignment(VAlign_Center);
		if (Extra)
		{
			UHorizontalBoxSlot* ExtraSlot = Row->AddChildToHorizontalBox(Extra);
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
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// 뒤를 살짝 어둡게
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Dim"));
	Dim->SetBrushColor(FLinearColor(0.02f, 0.03f, 0.08f, 0.55f));
	UOverlaySlot* DimSlot = Root->AddChildToOverlay(Dim);
	DimSlot->SetHorizontalAlignment(HAlign_Fill);
	DimSlot->SetVerticalAlignment(VAlign_Fill);

	// 가운데 크림색 카드
	USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardSize"));
	CardSize->SetWidthOverride(560.f);
	UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
	Card->SetBrush(FSlateRoundedBoxBrush(Cream, 32.f, Navy, 6.f));
	Card->SetPadding(FMargin(44.f, 34.f, 44.f, 40.f));
	CardSize->SetContent(Card);
	CardSize->SetRenderTransformAngle(-1.f);
	UOverlaySlot* CardSlot = Root->AddChildToOverlay(CardSize);
	CardSlot->SetHorizontalAlignment(HAlign_Center);
	CardSlot->SetVerticalAlignment(VAlign_Center);

	Pages = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("Pages"));
	Card->SetContent(Pages);

	UButton* Tmp = nullptr;

	// ---- 0: 일시 정지 화면
	UVerticalBox* Main = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainPage"));
	Pages->AddChild(Main);
	UTextBlock* Title = MakeCartoonText(WidgetTree, TEXT("PauseTitle"), LOCTEXT("PauseTitle", "잠깐!"), 72, Coral, FLinearColor::White, 7);
	Title->SetRenderTransformAngle(-4.f);
	AddRow(Main, Title, 0.f, HAlign_Center);
	AddRow(Main, MakeCartoonText(WidgetTree, TEXT("PauseHint"), LOCTEXT("PauseHint", "경기는 멈추지 않아요"), 20, Navy, Navy, 0), 0.f, HAlign_Center);

	AddRow(Main, MakePillButton(WidgetTree, TEXT("ResumeButton"), LOCTEXT("Resume", "계속하기"), Mint, Navy, 30, 70.f, -1.5f, Tmp), 24.f);
	ResumeButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("SettingsButton"), LOCTEXT("Settings", "설정"), Sky, FLinearColor::White, 26, 62.f, 1.f, Tmp));
	SettingsButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("LeaveButton"), LOCTEXT("Leave", "메인 메뉴로 나가기"), Coral, FLinearColor::White, 24, 60.f, -1.f, Tmp));
	LeaveButton = Tmp;
	AddRow(Main, MakePillButton(WidgetTree, TEXT("QuitButton"), LOCTEXT("Quit", "게임 종료"), FLinearColor::White, Navy, 22, 54.f, 1.f, Tmp));
	QuitButton = Tmp;

	// ---- 1: 설정 화면
	UVerticalBox* Settings = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsPage"));
	Pages->AddChild(Settings);
	UTextBlock* SetTitle = MakeCartoonText(WidgetTree, TEXT("SettingsTitle"), LOCTEXT("SettingsTitle", "설정"), 64, Sky, FLinearColor::White, 7);
	SetTitle->SetRenderTransformAngle(3.f);
	AddRow(Settings, SetTitle, 0.f, HAlign_Center);

	AddRow(Settings, SettingRow(WidgetTree, TEXT("WindowRow"), LOCTEXT("WindowMode", "화면 모드"),
		MakePillButton(WidgetTree, TEXT("WindowModeButton"), FText::GetEmpty(), FLinearColor::White, Navy, 20, 50.f, 0.f, Tmp)), 22.f);
	WindowModeButton = Tmp;
	WindowModeText = LabelOf(Tmp);

	AddRow(Settings, SettingRow(WidgetTree, TEXT("QualityRow"), LOCTEXT("Quality", "그래픽 품질"),
		MakePillButton(WidgetTree, TEXT("QualityButton"), FText::GetEmpty(), FLinearColor::White, Navy, 20, 50.f, 0.f, Tmp)), 12.f);
	QualityButton = Tmp;
	QualityText = LabelOf(Tmp);

	SensitivitySlider = MakeSlider(WidgetTree, TEXT("SensitivitySlider"), SensMin, SensMax, 0.1f);
	SensitivityText = MakeCartoonText(WidgetTree, TEXT("SensitivityValue"), FText::GetEmpty(), 20, Navy, Navy, 0);
	AddRow(Settings, SettingRow(WidgetTree, TEXT("SensRow"), LOCTEXT("Sensitivity", "마우스 감도"), SensitivitySlider, SensitivityText), 18.f);

	VolumeSlider = MakeSlider(WidgetTree, TEXT("VolumeSlider"), 0.f, 1.f, 0.05f);
	VolumeText = MakeCartoonText(WidgetTree, TEXT("VolumeValue"), FText::GetEmpty(), 20, Navy, Navy, 0);
	AddRow(Settings, SettingRow(WidgetTree, TEXT("VolumeRow"), LOCTEXT("Volume", "소리 크기"), VolumeSlider, VolumeText), 18.f);

	AddRow(Settings, MakePillButton(WidgetTree, TEXT("BackButton"), LOCTEXT("Back", "뒤로"), Navy, FLinearColor::White, 26, 60.f, -1.f, Tmp), 28.f);
	BackButton = Tmp;
}

void UVTPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)     ResumeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResume);
	if (SettingsButton)   SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleOpenSettings);
	if (LeaveButton)      LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeave);
	if (QuitButton)       QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuit);
	if (BackButton)       BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBack);
	if (WindowModeButton) WindowModeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleWindowMode);
	if (QualityButton)    QualityButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuality);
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
	// 키보드·패드로 바로 고를 수 있게 첫 버튼에 포커스
	if (UButton* First = Page == 0 ? ResumeButton.Get() : WindowModeButton.Get())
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
	RemoveFromParent();
	OnClosed.Broadcast();
}

void UVTPauseMenuWidget::HandleResume()
{
	CloseMenu();
}

void UVTPauseMenuWidget::HandleOpenSettings()
{
	RefreshSettingTexts();
	ShowPage(1);
}

void UVTPauseMenuWidget::HandleBack()
{
	if (!bSettingsOnly && Pages && Pages->GetActiveWidgetIndex() == 1)
	{
		ShowPage(0);
		return;
	}
	CloseMenu();
}

void UVTPauseMenuWidget::HandleLeave()
{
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
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UVTPauseMenuWidget::HandleWindowMode()
{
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
}

void UVTPauseMenuWidget::RefreshSettingTexts()
{
	if (const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		if (WindowModeText)
		{
			switch (Settings->GetFullscreenMode())
			{
			case EWindowMode::Fullscreen:         WindowModeText->SetText(LOCTEXT("Full", "전체 화면")); break;
			case EWindowMode::WindowedFullscreen: WindowModeText->SetText(LOCTEXT("Borderless", "테두리 없는 전체 화면")); break;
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
	if (VolumeText)
	{
		VolumeText->SetText(FText::Format(LOCTEXT("Percent", "{0}%"), FText::AsNumber(FMath::RoundToInt(VTUserSettings::GetMasterVolume() * 100.f))));
	}
}

#undef LOCTEXT_NAMESPACE
