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
			if (Mapping.Action.Get() == Action || Mapping.Key == Key)
			{
				TestTrue(Description, Mapping.Action.Get() == Action && Mapping.Key == Key);
				++MatchingMappings;
			}
		}
		TestEqual(Description, MatchingMappings, 1);
	};

	TestMapping(TEXT("Combo maps only to left click"), Controller->PunchAction.Get(), EKeys::LeftMouseButton);
	TestMapping(TEXT("Standalone kick maps only to F"), Controller->KickAction.Get(), EKeys::F);
	TestMapping(TEXT("Guard maps only to right click"), Controller->GuardAction.Get(), EKeys::RightMouseButton);
	return true;
}

#endif
