#if WITH_DEV_AUTOMATION_TESTS

#include "VTBotController.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../Pawns/VTCranePawn.h"
#include "../Pawns/VTGhostPawn.h"
#include "../VTGameMode.h"
#include "../VTGameState.h"
#include "../VTPlayerController.h"
#include "../VTPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTBotIsAPlayerTest, "VendingTower.Bot.CountsAsPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTBotIsAPlayerTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->InitializeActorsForPlay(FURL());
	AVTGameMode* GM = World->SpawnActor<AVTGameMode>();
	AVTGameState* GS = World->SpawnActor<AVTGameState>();
	GM->GameState = GS;
	World->SetGameState(GS);
	GM->PlayersToStart = 2;

	auto AddState = [World, GS](AController* Controller, int32 Id, bool bHost)
	{
		AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
		PS->SetPlayerId(Id);
		PS->SetOwner(Controller);
		Controller->PlayerState = PS;
		PS->SetHost(bHost);
		PS->SetReady(!bHost);
		GS->AddPlayerState(PS);
		return PS;
	};
	AVTPlayerController* Human = World->SpawnActor<AVTPlayerController>();
	AVTPlayerState* HumanState = AddState(Human, 1, true);
	TestFalse(TEXT("One human alone cannot start"), GM->CanStartMatch());
	AVTBotController* Bot = World->SpawnActor<AVTBotController>();
	AVTPlayerState* BotState = AddState(Bot, 2, false);
	TestTrue(TEXT("The AI fills the second seat"), GM->CanStartMatch());

	GM->SkipPhase();
	TestEqual(TEXT("AI hears about the phase"), Bot->GetGameplayPhase(), EVTMatchPhase::Explore);
	TestNotNull(TEXT("AI explores with the same pawn"), Cast<AVTGhostPawn>(Bot->GetPawn()));
	if (AVTGhostPawn* Ghost = Cast<AVTGhostPawn>(Bot->GetPawn()))
	{
		TestFalse(TEXT("The host neither sees nor hears the AI explore"), Ghost->ShowsEffectsHere());
	}

	GM->SkipPhase();
	AVTTower* BotTower = Cast<AVTTower>(BotState->Tower);
	AVTTower* HumanTower = Cast<AVTTower>(HumanState->Tower);
	AVTCranePawn* Crane = Cast<AVTCranePawn>(Bot->GetPawn());
	if (!TestNotNull(TEXT("AI tower"), BotTower) || !TestNotNull(TEXT("Human tower"), HumanTower)
		|| !TestNotNull(TEXT("AI crane"), Crane)) return false;
	Crane->Tick(0.f);
	TestTrue(TEXT("AI crane is loaded"), Crane->CanDropNow());
	Crane->Drop();
	TestEqual(TEXT("AI stacks an item"), BotTower->GetItemCount(), 1);
	TestFalse(TEXT("AI has to wait for the next item"), Crane->CanDropNow());
	HumanTower->AddItem(EVTItemKind::Can, 0.f, 300.f);
	TestTrue(TEXT("AI height counts for the result"), BotState->TowerHeight > 0.f);

	GM->SkipPhase();
	AVTVendingCharacter* BotFighter = Cast<AVTVendingCharacter>(Bot->GetPawn());
	if (!TestNotNull(TEXT("AI fighter"), BotFighter) || !TestNotNull(TEXT("Human fighter"), Cast<AVTVendingCharacter>(Human->GetPawn()))) return false;
	const float Before = HumanTower->GetTopItem()->GetCurrentHP();
	HumanTower->ApplyDamageToTop(10.f, Bot);
	TestEqual(TEXT("AI damages the human tower"), HumanTower->GetTopItem()->GetCurrentHP(), Before - 10.f);
	const float OwnBefore = BotTower->GetTopItem()->GetCurrentHP();
	BotTower->ApplyDamageToTop(10.f, Bot);
	TestEqual(TEXT("AI cannot damage its own tower"), BotTower->GetTopItem()->GetCurrentHP(), OwnBefore);
	const FVector Aim(100.f, 200.f, 300.f);
	Bot->SetAimPoint(Aim);
	BotFighter->ApplyFighterDamage(1.e6f, Cast<AVTVendingCharacter>(Human->GetPawn()), false, FVector::ZeroVector);
	TestTrue(TEXT("AI fighter can be knocked out"), BotFighter->IsDead());

	BotTower->ApplyDamageToTop(1.e6f, Human);
	TestEqual(TEXT("Breaking the AI tower ends the duel"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("The human wins"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(HumanState));
	TestEqual(TEXT("AI hears about the result"), Bot->GetGameplayPhase(), EVTMatchPhase::Result);

	GM->SkipPhase();
	TestNull(TEXT("AI pawn is gone in the room"), Bot->GetPawn());
	TestTrue(TEXT("AI stays ready for the next match"), BotState->bIsReady);
	TestFalse(TEXT("The human is not"), HumanState->bIsReady);
	TestTrue(TEXT("A rematch can start"), GM->CanStartMatch());
	return true;
}

#endif
