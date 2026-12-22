#if WITH_DEV_AUTOMATION_TESTS

#include "VTBotController.h"
#include "VTBotNav.h"

#include "../Combat/VTVendingCharacter.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../Pawns/VTCranePawn.h"
#include "../Pawns/VTGhostPawn.h"
#include "../VTGameMode.h"
#include "../VTGameState.h"
#include "../VTPlayerController.h"
#include "../VTPlayerState.h"
#include "../VTSessionSubsystem.h"
#include "../VTSubwayTrain.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTSubwayTrainTest, "VendingTower.Subway.Train",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTSubwayTrainTest::RunTest(const FString& Parameters)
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
	AVTBotController* Bots[2];
	AVTPlayerState* States[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Bots[Index] = World->SpawnActor<AVTBotController>();
		States[Index] = World->SpawnActor<AVTPlayerState>();
		States[Index]->SetPlayerId(Index + 1);
		States[Index]->SetOwner(Bots[Index]);
		Bots[Index]->PlayerState = States[Index];
		States[Index]->SetHost(Index == 0);
		States[Index]->SetReady(true);
		GS->AddPlayerState(States[Index]);
	}
	GM->SkipPhase();
	GM->SkipPhase();
	AVTTower* Towers[2] = { Cast<AVTTower>(States[0]->Tower), Cast<AVTTower>(States[1]->Tower) };
	if (!TestNotNull(TEXT("First tower"), Towers[0]) || !TestNotNull(TEXT("Second tower"), Towers[1])) return false;
	for (AVTTower* Tower : Towers) Tower->AddItem(EVTItemKind::Can, 0.f, 300.f);

	// 탑과 캐릭터를 하나는 선로 위에, 하나는 승강장에 둔다
	World->TimeSeconds = 100.0;      // 이미 출발한 열차를 만들 수 있게
	AVTSubwayTrain* Train = World->SpawnActor<AVTSubwayTrain>(FVector(0.0, 925.0, -110.0), FRotator::ZeroRotator);
	Towers[0]->SetActorLocation(FVector(300.0, 925.0, -110.0));
	Towers[1]->SetActorLocation(FVector(300.0, 500.0, 0.0));
	TestTrue(TEXT("The lane is known"), AVTSubwayTrain::IsOnTrack(World, FVector(-2000.0, 900.0, 0.0)));
	TestFalse(TEXT("The platform is safe"), AVTSubwayTrain::IsOnTrack(World, FVector(-2000.0, 650.0, 0.0)));

	const float TowerBefore = Towers[0]->GetTopItem()->GetCurrentHP();
	Train->SchedulePass(-Train->TravelHalf / Train->Speed);      // 지금 한가운데
	Train->Tick(0.f);
	TestEqual(TEXT("No damage while stacking"), Towers[0]->GetTopItem()->GetCurrentHP(), TowerBefore);

	GM->SkipPhase();
	AVTVendingCharacter* OnTrack = Cast<AVTVendingCharacter>(Bots[0]->GetPawn());
	AVTVendingCharacter* OnPlatform = Cast<AVTVendingCharacter>(Bots[1]->GetPawn());
	if (!TestNotNull(TEXT("First fighter"), OnTrack) || !TestNotNull(TEXT("Second fighter"), OnPlatform)) return false;
	OnTrack->SetActorLocation(FVector(-500.0, 950.0, -10.0));
	OnPlatform->SetActorLocation(FVector(-500.0, 600.0, 100.0));
	const float Full = OnPlatform->GetHealth();
	double X = 0.0;
	Train->SchedulePass(-Train->TravelHalf / Train->Speed);
	TestTrue(TEXT("The train is passing"), Train->GetTrainOffset(X) && FMath::Abs(X) < 100.0);
	Train->Tick(0.f);
	Train->Tick(0.f);
	TestTrue(TEXT("The train kills at once"), OnTrack->IsDead());
	TestEqual(TEXT("The platform is not hit"), OnPlatform->GetHealth(), Full);
	TestTrue(TEXT("A tower on the track is damaged"), !IsValid(Towers[0]->GetTopItem()) || Towers[0]->GetTopItem()->GetCurrentHP() < TowerBefore);
	TestEqual(TEXT("A tower on the platform is not"), Towers[1]->GetTopItem()->GetCurrentHP(), TowerBefore);

	// AI 가 피할 수 있게: 안내음부터 다 지나갈 때까지만 위험하다
	const FVector Lane(-500.0, 950.0, -10.0);
	FVector Away;
	Train->SchedulePass(3.f);
	TestTrue(TEXT("Dangerous from the warning on"), AVTSubwayTrain::IsTrainComing(World, Lane, 60.0, Away));
	TestTrue(TEXT("The way out is the nearer platform"), Away.Y > 0.9);
	TestFalse(TEXT("The platform stays safe"), AVTSubwayTrain::IsTrainComing(World, FVector(-500.0, 600.0, 100.0), 60.0, Away));
	Train->SchedulePass(-2.f * Train->TravelHalf / Train->Speed - 1.f);
	TestFalse(TEXT("Safe again once it is gone"), AVTSubwayTrain::IsTrainComing(World, Lane, 60.0, Away));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTBotLevelTest, "VendingTower.Bot.Levels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTBotLevelTest::RunTest(const FString& Parameters)
{
	AVTBotController* Bots[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Bots[Index] = NewObject<AVTBotController>();
		Bots[Index]->SetLevel(static_cast<EVTBotLevel>(Index));
	}
	for (int32 Index = 1; Index < 3; ++Index)
	{
		TestTrue(TEXT("Stacks straighter"), Bots[Index]->DropError < Bots[Index - 1]->DropError);
		TestTrue(TEXT("Throws straighter"), Bots[Index]->ThrowError < Bots[Index - 1]->ThrowError);
		TestTrue(TEXT("Punches faster"), Bots[Index]->PunchPause < Bots[Index - 1]->PunchPause);
		TestTrue(TEXT("Guards more"), Bots[Index]->GuardChance > Bots[Index - 1]->GuardChance);
		TestTrue(TEXT("Sees farther"), Bots[Index]->TowerSight > Bots[Index - 1]->TowerSight);
	}

	FVTRoomCreateOptions Room;
	Room.BotCount = 2;
	TestEqual(TEXT("A duel room has no AI seats"), Room.GetEffectiveBotCount(), 0);
	Room.MaxPlayers = 1;
	TestEqual(TEXT("A solo room does"), Room.GetEffectiveBotCount(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTBotSpotTest, "VendingTower.Bot.SpotVariety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTBotSpotTest::RunTest(const FString& Parameters)
{
	// 아홉 구역마다 바닥 자리 열 개와 지붕 자리 두 개. 한 구역만 유난히 잘 숨는다
	const FBox2D Area(FVector2D(0, 0), FVector2D(6000, 6000));
	TArray<AVTBotController::FSpot> Spots;
	for (int32 Zone = 0; Zone < 9; ++Zone)
	{
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const FVector Anchor(Zone % 3 * 2000 + 150 + Index * 150, Zone / 3 * 2000 + 1000, Index < 10 ? 0 : 400);
			Spots.Add({ Anchor, 0, (Zone == 0 ? 0.9f : 0.6f) - 0.05f * (Index % 10) });
		}
	}
	float Score[3] = {};
	for (int32 Level = 0; Level < 3; ++Level)
	{
		AVTBotController* Bot = NewObject<AVTBotController>();
		Bot->SetLevel(static_cast<EVTBotLevel>(Level));
		int32 Zones[9] = {};
		int32 High = 0;
		for (int32 Try = 0; Try < 900; ++Try)
		{
			const AVTBotController::FSpot& Spot = Spots[Bot->ChooseSpot(Spots, Area, {}, {})];
			++Zones[AVTBotController::ZoneOf(Spot.Anchor, Area)];
			High += Spot.Anchor.Z > 150.0;
			Score[Level] += Spot.Score / 900.f;
		}
		for (const int32 Used : Zones) TestTrue(TEXT("Every zone gets used and none is a habit"), Used > 40 && Used < 200);
		TestTrue(TEXT("Roofs about a third of the time"), High > 220 && High < 410);
	}
	TestTrue(TEXT("Harder AI hides better"), Score[0] < Score[1] && Score[1] < Score[2]);

	AVTBotController* Bot = NewObject<AVTBotController>();
	const TArray<FVector> Taken = { FVector(1000, 1000, 0) };
	UVTBotMemory* Memory = NewObject<UVTBotMemory>(NewObject<UGameInstance>(GEngine));
	Memory->Remember(TEXT("A"), FVector(5000, 5000, 0));
	bool bNear = false;
	for (int32 Try = 0; Try < 300; ++Try)
	{
		const FVector Anchor = Spots[Bot->ChooseSpot(Spots, Area, Taken, Memory->GetRecent(TEXT("A")))].Anchor;
		bNear |= FVector::Dist2D(Anchor, Taken[0]) < 900.0 || FVector::Dist2D(Anchor, FVector(5000, 5000, 0)) < 1200.0;
	}
	TestFalse(TEXT("Keeps away from the other AI and the last spot"), bNear);
	TestEqual(TEXT("Each map has its own memory"), Memory->GetRecent(TEXT("B")).Num(), 0);
	for (int32 Index = 0; Index < 9; ++Index) Memory->Remember(TEXT("A"), FVector(Index, 0, 0));
	TestEqual(TEXT("Old spots are forgotten"), Memory->GetRecent(TEXT("A")).Num(), 6);
	TestTrue(TEXT("Still picks when every spot is near an old one"), Bot->ChooseSpot({ Spots[0] }, Area, { Spots[0].Anchor }, { Spots[0].Anchor }) == 0);
	TestEqual(TEXT("Nothing to pick"), Bot->ChooseSpot({}, Area, {}, {}), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTBotNavTest, "VendingTower.Bot.Paths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTBotNavTest::RunTest(const FString& Parameters)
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
	auto AddBox = [World](const FVector& Centre, const FVector& Size)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Box->SetBoxExtent(Size * 0.5);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Actor->SetRootComponent(Box);
		Box->RegisterComponent();
		Actor->SetActorLocation(Centre);
	};
	AddBox(FVector(0, 0, -10), FVector(5000, 5000, 20));
	AddBox(FVector(0, 0, 200), FVector(40, 2000, 400));          // 돌아가야 하는 벽
	AddBox(FVector(1500, 1500, 110), FVector(400, 400, 220));    // 2단 점프로 오르는 상자
	AddBox(FVector(-1500, 1500, 250), FVector(600, 600, 500));   // 갈고리로만 가는 지붕
	AddBox(FVector(1500, -1500, 600), FVector(500, 500, 1200));  // 갈고리도 안 닿는 탑

	UVTBotNav* Nav = World->GetSubsystem<UVTBotNav>();
	if (!TestNotNull(TEXT("Nav"), Nav)) return false;
	Nav->BuildNow();
	const FVector Start(-600, 0, 0);
	auto Count = [&](const FVector& Goal, EVTBotMove Move)
	{
		TArray<FVTBotStep> Path;
		const int32 Node = Nav->FindNode(Goal, 120.f);
		if (Node == INDEX_NONE || !Nav->FindPath(Start, Node, Path)) return -1;
		int32 Found = 0;
		for (const FVTBotStep& Step : Path) Found += Step.Move == Move;
		return Found;
	};
	TestTrue(TEXT("Walks around the wall"), Count(FVector(600, 0, 0), EVTBotMove::Walk) >= 2);
	TestEqual(TEXT("No jump on flat ground"), Count(FVector(600, 0, 0), EVTBotMove::Jump), 0);
	TestEqual(TEXT("Jumps onto the box"), Count(FVector(1500, 1500, 220), EVTBotMove::Jump), 1);
	TestEqual(TEXT("Hooks onto the roof"), Count(FVector(-1500, 1500, 500), EVTBotMove::Hook), 1);
	TestEqual(TEXT("Nothing leads to the high tower"), Count(FVector(1500, -1500, 1200), EVTBotMove::Hook), -1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTBotMoveTest, "VendingTower.Bot.FindsTowers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTBotMoveTest::RunTest(const FString& Parameters)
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
	auto AddBox = [World](const FVector& Centre, const FVector& Size)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Box->SetBoxExtent(Size * 0.5);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Actor->SetRootComponent(Box);
		Box->RegisterComponent();
		Actor->SetActorLocation(Centre);
	};
	AddBox(FVector(0, 0, -10), FVector(5000, 5000, 20));
	AddBox(FVector(0, 0, 200), FVector(40, 2000, 400));

	AVTBotController* Bot = World->SpawnActor<AVTBotController>();
	AVTBotController* Enemy = World->SpawnActor<AVTBotController>();
	AVTVendingCharacter* Fighter = World->SpawnActor<AVTVendingCharacter>(FVector(-600, 0, 92), FRotator::ZeroRotator);
	AVTTower* Theirs = World->SpawnActor<AVTTower>(FVector(600, 0, 0), FRotator::ZeroRotator);
	AVTTower* Mine = World->SpawnActor<AVTTower>(FVector(-1000, 600, 0), FRotator::ZeroRotator);
	if (!Bot || !Enemy || !Fighter || !Theirs || !Mine) return false;
	Bot->Possess(Fighter);
	Theirs->SetOwner(Enemy);
	Mine->SetOwner(Bot);
	Enemy->HandlePhaseChanged(EVTMatchPhase::Stack);
	Bot->HandlePhaseChanged(EVTMatchPhase::Stack);
	Theirs->AddItem(EVTItemKind::Can, 0.f, 200.f);
	Mine->AddItem(EVTItemKind::Can, 0.f, 200.f);
	if (!TestEqual(TEXT("Both towers have an item"), Theirs->GetItemCount() + Mine->GetItemCount(), 2)) return false;

	UVTBotNav* Nav = World->GetSubsystem<UVTBotNav>();
	Nav->BuildNow();
	Bot->LookAround(Fighter);
	TestTrue(TEXT("Does not know a tower behind a wall, nor counts its own"), Bot->KnownTowers.IsEmpty());
	bool bJump = false;
	const int32 Node = Bot->FindStrikeNode(Fighter, Theirs, bJump);
	if (TestTrue(TEXT("Finds a spot to punch the tower from"), Node != INDEX_NONE))
	{
		TestTrue(TEXT("Close to the tower"), FVector::Dist2D(Nav->GetNodeFeet(Node), Theirs->GetActorLocation()) < 235.0);
		TestFalse(TEXT("No jump needed on flat ground"), bJump);
	}
	Fighter->SetActorLocation(FVector(1200, 300, 92));
	Bot->LookAround(Fighter);
	TestTrue(TEXT("Knows the tower once it is in sight"), Bot->KnownTowers.Contains(Theirs));
	TestFalse(TEXT("Never hunts its own tower"), Bot->KnownTowers.Contains(Mine));
	return true;
}

#endif
