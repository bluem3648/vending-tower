#if WITH_DEV_AUTOMATION_TESTS

#include "VTPlayerController.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTFightInputMappingTest, "VendingTower.Input.DefaultFightMappings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTFightInputMappingTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	// Spawning the controller must run PostInitializeComponents to create its default mappings.
	World->InitializeActorsForPlay(FURL());

	const AVTPlayerController* Controller = World->SpawnActor<AVTPlayerController>();
	if (!TestNotNull(TEXT("Test controller"), Controller)) return false;

	const UInputMappingContext* Fight = Controller->PhaseMappings.FindRef(EVTMatchPhase::Fight);
	if (!TestNotNull(TEXT("Default Fight mapping context"), Fight)) return false;

	auto TestMapping = [this, Fight](const TCHAR* Description, const UInputAction* Action, const FKey& Key)
	{
		if (!TestNotNull(Description, Action)) return;

		int32 MatchingMappings = 0;
		for (const FEnhancedActionKeyMapping& Mapping : Fight->GetMappings())
		{
			if (Mapping.Key.IsGamepadKey()) continue;
			if (Mapping.Action.Get() == Action || Mapping.Key == Key)
			{
				TestTrue(Description, Mapping.Action.Get() == Action && Mapping.Key == Key);
				++MatchingMappings;
			}
		}
		TestEqual(Description, MatchingMappings, 1);
	};

	TestMapping(TEXT("Combo maps only to left click"), Controller->PunchAction.Get(), EKeys::LeftMouseButton);
	// Kick has no key: left-click combo covers kicks.
	TestMapping(TEXT("Guard maps only to right click"), Controller->GuardAction.Get(), EKeys::RightMouseButton);

	// 게임패드로도 모든 동작을 할 수 있고, 한 단계 안에서 버튼 하나는 동작 하나만 한다
	const auto CheckPad = [this, Controller](EVTMatchPhase Phase, std::initializer_list<const UInputAction*> Actions)
	{
		const UInputMappingContext* Context = Controller->PhaseMappings.FindRef(Phase);
		if (!TestNotNull(TEXT("Mapping context"), Context)) return;
		for (const UInputAction* Action : Actions)
		{
			TestTrue(TEXT("Every action has a gamepad key"), Context->GetMappings().ContainsByPredicate([Action](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action.Get() == Action && Mapping.Key.IsGamepadKey();
			}));
		}
		TSet<FKey> Used;
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			TestFalse(*FString::Printf(TEXT("%s is used once"), *Mapping.Key.ToString()), Used.Contains(Mapping.Key));
			Used.Add(Mapping.Key);
		}
	};
	CheckPad(EVTMatchPhase::Explore, { Controller->MoveAction, Controller->MouseLookAction, Controller->ConfirmAction, Controller->JumpAction, Controller->DashAction, Controller->HookAction });
	CheckPad(EVTMatchPhase::Stack, { Controller->DropAction });
	CheckPad(EVTMatchPhase::Fight, { Controller->MoveAction, Controller->MouseLookAction, Controller->JumpAction, Controller->PunchAction, Controller->GuardAction,
		Controller->DashAction, Controller->ThrowAction, Controller->HookAction, Controller->EmoteActions[0], Controller->EmoteActions[1], Controller->EmoteActions[2], Controller->EmoteActions[3] });
	return true;
}

#endif
