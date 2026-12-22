#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/VTVendingCharacter.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Items/VTTower.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Pawns/VTCranePawn.h"
#include "Pawns/VTGhostPawn.h"
#include "UnrealClient.h"
#include "VTGameMode.h"
#include "VTHUDWidget.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTTutorial.h"
#include "VendingTower.h"

// 튜토리얼을 처음부터 끝까지 실제 키 입력으로 해 본다. 실제 맵에서만 돈다:
//   UnrealEditor-Cmd <project> "/Game/VendingTower/Maps/L_Arena?Tutorial=1" -game -RenderOffscreen
//   -ExecCmds="Automation RunTests VendingTower.Tutorial; Quit"   (-TutorialShots: 멈출 때마다 화면 사진, -TutorialPad: 게임패드로)
class FVTPlayTutorial : public IAutomationLatentCommand
{
public:
	FVTPlayTutorial(FAutomationTestBase* InTest, UWorld* InWorld) : Test(InTest), World(InWorld)
	{
		bShots = FParse::Param(FCommandLine::Get(), TEXT("TutorialShots"));
		bPad = FParse::Param(FCommandLine::Get(), TEXT("TutorialPad"));
	}

	virtual bool Update() override
	{
		const double Now = FPlatformTime::Seconds();
		if (Began == 0.0) Began = Now;
		AVTTutorial* Tutorial = World.IsValid() ? AVTTutorial::Get(World.Get()) : nullptr;
		AVTPlayerController* PC = World.IsValid() ? Cast<AVTPlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (Now - Began > 240.0)
		{
			Test->AddError(FString::Printf(TEXT("튜토리얼이 과목 %d 에서 끝나지 않음"), Tutorial ? static_cast<int32>(Tutorial->GetLesson()) : -1));
			return true;
		}
		if (!Tutorial || !PC || !Tutorial->GetWidget()) return false;

		const EVTLesson Lesson = Tutorial->GetLesson();
		if (Lesson == EVTLesson::Done)
		{
			ReleaseAll(*PC);
			if (DoneAt == 0.0) DoneAt = Now;
			if (Now - DoneAt > 2.6 && bShots && !bEndShot) { bEndShot = true; Shot(); }
			if (Now - DoneAt < 3.4) return false;
			Test->TestEqual(TEXT("멈추고 알려 준 횟수"), Prompts, 10);
			Test->TestEqual(TEXT("끝나면 시간이 다시 흐름"), UGameplayStatics::GetGlobalTimeDilation(PC), 1.f);
			return true;
		}

		if (Tutorial->IsFrozen())
		{
			if (!bWasFrozen)
			{
				bWasFrozen = true;
				FrozenAt = Now;
				++Prompts;
				ReleaseAll(*PC);
				FrozenLocation = PC->GetPawn()->GetActorLocation();
				if (bShots) ShotAt = Now + 0.5;
			}
			if (ShotAt > 0.0 && Now > ShotAt) { ShotAt = 0.0; Shot(); }
			// 다른 키로는 안 풀린다
			if (Now - FrozenAt > 0.7 && !bWrongTried)
			{
				bWrongTried = true;
				if (Lesson == EVTLesson::Hook) CheckSkillKeys(*PC);
				Press(*PC, EKeys::Four);
			}
			if (Now - FrozenAt > 0.9 && Now - FrozenAt < 1.0)
			{
				Test->TestTrue(TEXT("멈춘 동안 움직이지 않음"), FVector::Dist(FrozenLocation, PC->GetPawn()->GetActorLocation()) < 3.0);
				Release(*PC, EKeys::Four);
			}
			if (Now - FrozenAt > 1.1)
			{
				for (const UInputAction* Action : Tutorial->GetAskedActions()) Press(*PC, KeyOf(*PC, Action));
			}
			return false;
		}
		if (bWasFrozen)
		{
			bWasFrozen = false;
			bWrongTried = false;
			ResumedAt = Now;
		}
		if (Now - ResumedAt < 0.15) return false;   // 잠깐 누르고 있기
		if (Lesson != EVTLesson::Guard) ReleaseAll(*PC, KeyOf(*PC, PC->MoveAction));

		AVTVendingCharacter* Me = Cast<AVTVendingCharacter>(PC->GetPawn());
		AVTGameMode* GM = World->GetAuthGameMode<AVTGameMode>();
		const FKey Forward = KeyOf(*PC, PC->MoveAction);
		const auto Tap = [&](const UInputAction* Action, double Every)
		{
			if (Now - LastTap > Every) { LastTap = Now; Press(*PC, KeyOf(*PC, Action)); }
		};
		switch (Lesson)
		{
		case EVTLesson::Move:
			if (Tutorial->GetTarget().IsSet()) Walk(*PC, Tutorial->GetTarget().GetValue(), 60.0);
			break;
		case EVTLesson::PickSpot:
			Release(*PC, Forward);
			PC->SetControlRotation(FRotator(-38.0, PC->GetControlRotation().Yaw + (Now - ResumedAt > 3.0 ? 0.6 : 0.0), 0.0));
			break;
		case EVTLesson::StackMore:
			if (const AVTCranePawn* Crane = Cast<AVTCranePawn>(PC->GetPawn()))
			{
				if (Crane->CanDropNow() && FMath::Abs(Crane->GetSwingOffset() - Crane->GetSupportOffset()) < 8.f) Tap(PC->DropAction, 0.3);
			}
			break;
		case EVTLesson::Approach:
		case EVTLesson::BreakTower:
			if (Tutorial->GetTarget().IsSet() && Me && Walk(*PC, Tutorial->GetTarget().GetValue(), 100.0)) Tap(PC->PunchAction, 0.25);
			if (Me && Me->GetVelocity().Size2D() < 60.0 && Lesson == EVTLesson::BreakTower && Held.Contains(Forward)) Tap(PC->JumpAction, 0.4);
			break;
		case EVTLesson::Combo:
			Tap(PC->PunchAction, 0.2);
			break;
		case EVTLesson::Throw:
		case EVTLesson::Hook:
			if (const AVTVendingCharacter* Dummy = GM->GetPracticeDummy(); Dummy && Me)
			{
				const double Distance = FVector::Dist2D(Me->GetActorLocation(), Dummy->GetActorLocation());
				if (Lesson == EVTLesson::Hook && Distance < 400.0) Walk(*PC, Me->GetActorLocation() * 2.0 - Dummy->GetActorLocation(), 0.0);
				else
				{
					Release(*PC, Forward);
					// 조준선은 화면 가운데보다 조금 위에 있다
					const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
					FVector Start, Dir;
					int32 X = 0, Y = 0;
					PC->GetViewportSize(X, Y);
					const FRotator Want = (Dummy->GetActorLocation() - Eye).Rotation();
					FRotator Off = FRotator::ZeroRotator;
					if (X > 0 && PC->DeprojectScreenPositionToWorld(X * 0.5f, Y * 0.4f, Start, Dir)) Off = (Dir.Rotation() - PC->PlayerCameraManager->GetCameraRotation()).GetNormalized();
					PC->SetControlRotation(FRotator(Want.Pitch - Off.Pitch, Want.Yaw - Off.Yaw, 0.0));
				}
			}
			break;
		default:
			break;
		}
		return false;
	}

private:
	/** 스킬 칸 아래 이름표가 실제로 그 스킬을 쓰는 키인지 (0 돌진, 1 던지기, 2 갈고리) */
	void CheckSkillKeys(const AVTPlayerController& PC)
	{
		UInputAction* const Actions[3] = { PC.DashAction, PC.ThrowAction, PC.HookAction };
		for (int32 Skill = 0; Skill < 3; ++Skill)
		{
			const UBorder* Badge = PC.HUDWidget ? Cast<UBorder>(PC.HUDWidget->WidgetTree->FindWidget(*FString::Printf(TEXT("Skill%dKey"), Skill))) : nullptr;
			const UTextBlock* Label = Badge ? Cast<UTextBlock>(Badge->GetContent()) : nullptr;
			const TArray<FText> Names = PC.GetKeyNames({ Actions[Skill] });
			if (Test->TestTrue(TEXT("스킬 칸에 키 이름표가 있음"), Label && Names.Num() == 1))
			{
				Test->TestEqual(TEXT("스킬 칸의 키 이름"), Label->GetText().ToString(), Names[0].ToString());
			}
		}
	}
	FKey KeyOf(const AVTPlayerController& PC, const UInputAction* Action) const
	{
		return PC.FindKey(Action, bPad);
	}
	void Send(AVTPlayerController& PC, const FKey& Key, bool bDown) const
	{
		if (Key.IsAxis1D()) PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Axis, bDown ? 1.f : 0.f, 1));
		else PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}
	void Press(AVTPlayerController& PC, const FKey& Key)
	{
		if (Held.Contains(Key) && !Key.IsAxis1D()) return;
		Held.Add(Key);
		Send(PC, Key, true);
	}
	void Release(AVTPlayerController& PC, const FKey& Key)
	{
		if (Held.Remove(Key) > 0) Send(PC, Key, false);
	}
	void ReleaseAll(AVTPlayerController& PC, const FKey& Except = FKey())
	{
		for (const FKey& Key : Held.Array()) if (Key != Except) Release(PC, Key);
	}
	/** 그쪽으로 걸어간다. 다 왔으면 멈추고 true */
	bool Walk(AVTPlayerController& PC, const FVector& To, double Near)
	{
		const FKey Forward = KeyOf(PC, PC.MoveAction);
		const FVector From = PC.GetPawn()->GetActorLocation();
		PC.SetControlRotation(FRotator(-10.0, (To - From).Rotation().Yaw, 0.0));
		if (FVector::Dist2D(From, To) < Near)
		{
			Release(PC, Forward);
			return true;
		}
		Press(PC, Forward);
		return false;
	}
	void Shot()
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/Tutorial/T%02d.png"), ++Shots), true, false);
	}

	FAutomationTestBase* Test;
	TWeakObjectPtr<UWorld> World;
	TSet<FKey> Held;
	FVector FrozenLocation = FVector::ZeroVector;
	double Began = 0.0, FrozenAt = 0.0, ResumedAt = 0.0, LastTap = 0.0, DoneAt = 0.0, ShotAt = 0.0;
	int32 Prompts = 0, Shots = 0;
	bool bWasFrozen = false, bWrongTried = false, bShots = false, bPad = false, bEndShot = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTTutorialTest, "VendingTower.Tutorial.PlayThrough",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTTutorialTest::RunTest(const FString& Parameters)
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		const AVTGameMode* GM = Context.World() ? Context.World()->GetAuthGameMode<AVTGameMode>() : nullptr;
		if (Context.WorldType == EWorldType::Game && GM && GM->bTutorial)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FVTPlayTutorial(this, Context.World()));
			return true;
		}
	}
	AddInfo(TEXT("?Tutorial=1 로 연 맵에서만 돈다"));
	return true;
}

#endif
