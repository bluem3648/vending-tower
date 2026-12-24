#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "VTCreateRoomWidget.h"
#include "VTCreditsWidget.h"
#include "VTFindRoomWidget.h"
#include "VTInviteWidget.h"
#include "VTMainMenuWidget.h"
#include "VTPauseMenuWidget.h"

// 메인 메뉴를 게임패드 버튼만으로 돌아본다. 메인 메뉴 맵에서만 실제로 돌고, 다른 곳에서는 그냥 통과한다.
//   UnrealEditor-Cmd VendingTower.uproject /Game/VendingTower/Maps/L_MainMenu -game -nosteam -RenderOffscreen
//   -GameUserSettingsINI=<빈 임시 파일>  (내 설정을 건드리지 않게)  -MenuShots (화면 사진)
//   -ExecCmds="Automation RunTests VendingTower.Menu; Quit"
namespace
{
	struct FMenuStep
	{
		FKey Key;
		/** 누른 뒤 골라져 있어야 하는 버튼 (비어 있으면 보지 않는다) */
		FString Focus;
		/** 이 이름으로 사진을 남긴다 */
		FString Shot;
		TFunction<bool()> Check;
	};

	FString FocusedButton()
	{
		for (TObjectIterator<UButton> It; It; ++It)
		{
			if (It->HasKeyboardFocus()) return It->GetName();
		}
		return FString();
	}

	template <class T> T* OpenWindow()
	{
		for (TObjectIterator<T> It; It; ++It)
		{
			if (It->IsInViewport()) return *It;
		}
		return nullptr;
	}

	FString LabelText(UUserWidget* Window, const TCHAR* ButtonName)
	{
		const UButton* Button = Window ? Cast<UButton>(Window->WidgetTree->FindWidget(ButtonName)) : nullptr;
		const UTextBlock* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
		return Label ? Label->GetText().ToString() : FString();
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FVTMenuTour, FAutomationTestBase*, Test, TArray<FMenuStep>, Steps, int32, Index);

bool FVTMenuTour::Update()
{
	// Index 는 (단계 x 3): 누르기, 확인하기, 사진이 저장되길 기다리기
	static double NextTime = 0.0;
	const double Now = FPlatformTime::Seconds();
	if (Index == 0 && NextTime < Now - 60.0) NextTime = Now + 4.0;
	if (Now < NextTime) return false;
	const int32 StepIndex = Index / 3;
	if (!Steps.IsValidIndex(StepIndex)) return true;
	const FMenuStep& Step = Steps[StepIndex];
	const int32 Part = Index++ % 3;
	if (Part == 0)
	{
		if (Step.Key.IsValid())
		{
			const FKeyEvent Event(Step.Key, FModifierKeysState(), 0, false, 0, 0);
			FSlateApplication::Get().ProcessKeyDownEvent(Event);
			FSlateApplication::Get().ProcessKeyUpEvent(Event);
		}
		NextTime = Now + (Step.Shot.IsEmpty() ? 0.25 : 0.9);
	}
	else if (Part == 1)
	{
		const FString What = FString::Printf(TEXT("Step %d (%s)"), StepIndex, *Step.Key.ToString());
		if (!Step.Focus.IsEmpty()) Test->TestEqual(*What, FocusedButton(), Step.Focus);
		if (Step.Check) Test->TestTrue(*What, Step.Check());
		if (!Step.Shot.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("MenuShots")))
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("Menu") / Step.Shot + TEXT(".png"), true, false);
			NextTime = Now + 0.4;
		}
	}
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTMenuGamepadTest, "VendingTower.Menu.GamepadTour",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTMenuGamepadTest::RunTest(const FString& Parameters)
{
	if (GIsEditor || !OpenWindow<UVTMainMenuWidget>())
	{
		AddInfo(TEXT("Only runs in the main menu map"));
		return true;
	}
	const FKey Up = EKeys::Gamepad_DPad_Up, Down = EKeys::Gamepad_DPad_Down, Right = EKeys::Gamepad_DPad_Right;
	const FKey A = EKeys::Gamepad_FaceButton_Bottom, B = EKeys::Gamepad_FaceButton_Right;
	VTUserSettings::SetLanguage(TEXT("ko"));

	TArray<FMenuStep> Steps;
	if (!VTUserSettings::WasTutorialAsked())
	{
		Steps.Add({ EKeys::Invalid, FString(), TEXT("M01_first") });
		Steps.Add({ Down, TEXT("FirstTimeYes") });
		Steps.Add({ Down, TEXT("FirstTimeNo") });
		Steps.Add({ A });
	}
	const auto ToExtras = [&]
	{
		Steps.Add({ Down, TEXT("CreateButton") });
		Steps.Add({ Down, TEXT("FindButton") });
		Steps.Add({ Down, TEXT("TutorialButton") });
		Steps.Add({ Down, TEXT("SettingsButton") });
	};
	ToExtras();
	Steps.Add({ Right, TEXT("CreditsButton"), TEXT("M02_main_ko") });
	Steps.Add({ A, FString(), TEXT("M03_credits_ko"), [] { return OpenWindow<UVTCreditsWidget>() != nullptr; } });
	for (int32 Index = 0; Index < 7; ++Index) Steps.Add({ Down });
	Steps.Add({ Down, FString(), TEXT("M04_credits_more"), []
	{
		UVTCreditsWidget* Credits = OpenWindow<UVTCreditsWidget>();
		const UScrollBox* Scroll = Credits ? Cast<UScrollBox>(Credits->WidgetTree->FindWidget(TEXT("CreditsScroll"))) : nullptr;
		return Scroll && Scroll->GetScrollOffsetOfEnd() > 50.f && Scroll->GetScrollOffset() >= Scroll->GetScrollOffsetOfEnd() - 1.f;
	} });
	Steps.Add({ B, FString(), FString(), [] { return !OpenWindow<UVTCreditsWidget>(); } });
	ToExtras();
	Steps.Add({ A, TEXT("LanguageButton"), TEXT("M05_settings_ko") });
	Steps.Add({ A, TEXT("LanguageButton"), TEXT("M06_settings_en"), []
	{
		return LabelText(OpenWindow<UVTPauseMenuWidget>(), TEXT("BackButton")) == TEXT("Back") && LabelText(OpenWindow<UVTMainMenuWidget>(), TEXT("CreateButton")) == TEXT("Create Room");
	} });
	Steps.Add({ Down, TEXT("WindowModeButton") });
	Steps.Add({ Down, TEXT("QualityButton") });
	Steps.Add({ Down, TEXT("ImpactShakeButton") });
	Steps.Add({ Down });
	Steps.Add({ Right, FString(), FString(), [] { return VTUserSettings::GetMouseSensitivity() > 1.05f; } });
	Steps.Add({ Down });   // 전체 소리
	Steps.Add({ Down });   // 배경음악
	Steps.Add({ EKeys::Gamepad_DPad_Left, FString(), FString(), [] { return VTUserSettings::GetMusicVolume() < 0.97f && VTUserSettings::GetEffectsVolume() > 0.99f; } });
	Steps.Add({ Down });   // 효과음
	Steps.Add({ EKeys::Gamepad_DPad_Left, FString(), FString(), [] { return VTUserSettings::GetEffectsVolume() < 0.97f && VTUserSettings::GetMasterVolume() > 0.99f; } });
	Steps.Add({ Down, TEXT("BackButton"), TEXT("M07_settings_pad") });
	Steps.Add({ A, FString(), FString(), [] { return !OpenWindow<UVTPauseMenuWidget>(); } });
	Steps.Add({ Down, TEXT("CreateButton"), TEXT("M08_main_en") });
	Steps.Add({ A, FString(), TEXT("M09_create_en"), [] { return OpenWindow<UVTCreateRoomWidget>() != nullptr; } });
	Steps.Add({ Down, FString(), FString(), [] { return !FocusedButton().IsEmpty(); } });
	Steps.Add({ Down, FString(), TEXT("M10_create_pad"), [] { return !FocusedButton().IsEmpty(); } });
	// 맵 넘기기: 맵 셋, 랜덤, 다시 첫 맵
	const auto MapName = []
	{
		UVTCreateRoomWidget* Create = OpenWindow<UVTCreateRoomWidget>();
		const UTextBlock* Name = Create ? Cast<UTextBlock>(Create->WidgetTree->FindWidget(TEXT("MapNameText"))) : nullptr;
		return Name ? Name->GetText().ToString() : FString();
	};
	Steps.Add({ EKeys::Invalid, FString(), FString(), []
	{
		UVTCreateRoomWidget* Create = OpenWindow<UVTCreateRoomWidget>();
		UButton* Next = Create ? Cast<UButton>(Create->WidgetTree->FindWidget(TEXT("NextMapButton"))) : nullptr;
		if (Next) Next->SetKeyboardFocus();
		return Next != nullptr;
	} });
	Steps.Add({ A, TEXT("NextMapButton"), TEXT("M10b_map_wide"), [MapName] { return MapName() == TEXT("Warehouse Yard"); } });
	Steps.Add({ A, TEXT("NextMapButton"), TEXT("M10c_map_subway"), [MapName] { return MapName() == TEXT("Subway Station"); } });
	Steps.Add({ A, TEXT("NextMapButton"), TEXT("M10d_map_random"), [MapName] { return MapName() == TEXT("Random"); } });
	Steps.Add({ A, TEXT("NextMapButton"), FString(), [MapName] { return MapName() == TEXT("Container Alley"); } });
	Steps.Add({ EKeys::Gamepad_DPad_Left, TEXT("PrevMapButton") });
	// 혼자 + AI 는 칸이 가장 많다. 사진으로 창이 화면 안에 들어오는지 본다
	Steps.Add({ EKeys::Invalid, FString(), TEXT("M10e_solo"), []
	{
		UVTCreateRoomWidget* Create = OpenWindow<UVTCreateRoomWidget>();
		UButton* Solo = Create ? Cast<UButton>(Create->WidgetTree->FindWidget(TEXT("SoloButton"))) : nullptr;
		if (Solo) Solo->OnClicked.Broadcast();
		return Solo != nullptr;
	} });
	Steps.Add({ EKeys::Invalid, FString(), TEXT("M10f_solo_error"), []
	{
		if (UVTSessionSubsystem* Sessions = OpenWindow<UVTCreateRoomWidget>()->GetGameInstance()->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->OnSessionFailed.Broadcast(TEXT("Test message"));
		}
		return true;
	} });
	Steps.Add({ B, FString(), FString(), [] { return !OpenWindow<UVTCreateRoomWidget>(); } });
	Steps.Add({ Down, TEXT("CreateButton") });
	Steps.Add({ Down, TEXT("FindButton") });
	Steps.Add({ A, FString(), TEXT("M11_find_en"), [] { return OpenWindow<UVTFindRoomWidget>() != nullptr; } });
	Steps.Add({ B, FString(), FString(), [] { return !OpenWindow<UVTFindRoomWidget>(); } });
	// 친구 초대 창은 Steam 방에서만 열리므로 가짜 목록으로 그려 본다. 방이 없으니 초대는 실패로 보여야 한다
	Steps.Add({ EKeys::Invalid, FString(), FString(), []
	{
		UVTMainMenuWidget* Menu = OpenWindow<UVTMainMenuWidget>();
		UVTInviteWidget* Invite = Menu ? CreateWidget<UVTInviteWidget>(Menu->GetOwningPlayer(), UVTInviteWidget::StaticClass()) : nullptr;
		if (!Invite) return false;
		Invite->AddToViewport(90);
		Invite->ShowFriends({ { TEXT("CanKing"), true }, { TEXT("Vending Machine Enjoyer With A Very Long Name 1234567890"), true }, { TEXT("자판기장인"), false },
			{ TEXT("Soda"), false }, { TEXT("Snack"), false }, { TEXT("Bottle"), false }, { TEXT("Crane"), false } });
		Invite->InviteRow(2);
		Invite->SetKeyboardFocus();
		return true;
	} });
	Steps.Add({ EKeys::Invalid, FString(), TEXT("M12_invite") });
	Steps.Add({ B, FString(), FString(), [] { return !OpenWindow<UVTInviteWidget>(); } });
	ADD_LATENT_AUTOMATION_COMMAND(FVTMenuTour(this, Steps, 0));
	return true;
}

#endif
