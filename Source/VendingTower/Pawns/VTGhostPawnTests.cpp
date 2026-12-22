#include "VTGhostPawn.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../VTPlayerController.h"
#include "Components/BoxComponent.h"
#include "Engine/TriggerBox.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGhostAnchorTest, "VendingTower.Pawns.Ghost.AnchorValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTGhostAnchorTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }

    AVTGhostPawn* Ghost = World->SpawnActor<AVTGhostPawn>(FVector(0.0, 0.0, 150.0), FRotator::ZeroRotator);
    AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
    AActor* Floor = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Ghost"), Ghost) || !TestNotNull(TEXT("Controller"), PC)
        || !TestNotNull(TEXT("Floor"), Floor))
    {
        World->DestroyWorld(false);
        return false;
    }

    UBoxComponent* Surface = NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Surface);
    Surface->InitBoxExtent(FVector(5000.0, 5000.0, 10.0));
    Surface->SetCollisionProfileName(TEXT("BlockAll"));
    Surface->RegisterComponent();
    Surface->SetWorldLocation(FVector(0.0, 0.0, -10.0));
    World->InitializeActorsForPlay(FURL());
    Ghost->DispatchBeginPlay();
    PC->Possess(Ghost);

    const FVector_NetQuantize10 Candidate(20.0, 30.0, 0.0);
    const FVector_NetQuantize10 Confirmed(80.0, 90.0, 0.0);
    const FVector Spawn(0.0, 0.0, 0.0);    // the floor under the explorer
    TestEqual(TEXT("Spawn fallback"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    PC->SetGameplayPhase(EVTMatchPhase::Explore);
    Ghost->Server_SetAnchorCandidate_Implementation(Candidate);
    TestTrue(TEXT("Any flat floor nearby is accepted, no tag needed"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost).Equals(Candidate, 0.1));
    TestNotNull(TEXT("Explorer moves in the Explore phase"), Ghost->GetFightController());
    Ghost->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Explorer cannot attack"), Ghost->PendingAttacker.IsValid());
    Ghost->AnchorCandidate.Reset();
    Ghost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(2600.0, 0.0, 0.0));
    Ghost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(20.0, 30.0, 50.0));
    TestEqual(TEXT("Out-of-bounds and floating positions rejected"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    Surface->SetWorldRotation(FRotator(65.0, 0.0, 0.0));
    Ghost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(0.0, 0.0, 2.0));
    TestEqual(TEXT("Steep Buildable floor rejected"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);
    Surface->SetWorldRotation(FRotator::ZeroRotator);

    PC->SetGameplayPhase(EVTMatchPhase::Stack);
    Ghost->Server_ConfirmAnchor_Implementation(Confirmed);
    TestEqual(TEXT("Confirmation outside Explore rejected"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    PC->SetGameplayPhase(EVTMatchPhase::Explore);
    Ghost->Server_SetAnchorCandidate_Implementation(Candidate);
    TestTrue(TEXT("Valid candidate is used"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost).Equals(Candidate, 0.1));
    Ghost->Server_ConfirmAnchor_Implementation(Confirmed);
    Ghost->Server_SetAnchorCandidate_Implementation(Candidate);
    TestTrue(TEXT("Confirmation takes precedence"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost).Equals(Confirmed, 0.1));
    Ghost->Server_ConfirmAnchor_Implementation(Candidate);
    TestTrue(TEXT("Confirmation can be replaced"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost).Equals(Candidate, 0.1));

    ATriggerBox* Bounds = World->SpawnActor<ATriggerBox>(FVector(0.0, 0.0, 650.0), FRotator::ZeroRotator);
    Bounds->Tags.Add(TEXT("VTExploreBounds"));
    UBoxComponent* BoundsBox = Bounds->FindComponentByClass<UBoxComponent>();
    BoundsBox->SetBoxExtent(FVector(3200.0, 3200.0, 650.0));
    BoundsBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (const double SpawnY : {-2900.0, 2900.0})
    {
        AVTGhostPawn* ArenaGhost = World->SpawnActor<AVTGhostPawn>(
            FVector(0.0, SpawnY, 300.0), FRotator::ZeroRotator);
        ArenaGhost->DispatchBeginPlay();
        PC->Possess(ArenaGhost);

        const FVector_NetQuantize10 Near(300.0, SpawnY, 0.0);
        ArenaGhost->Server_SetAnchorCandidate_Implementation(Near);
        TestEqual(TEXT("Both arena starts can place nearby"), ArenaGhost->GetTowerAnchor_Implementation(), FVector(Near));

        ArenaGhost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(0.0, -SpawnY, 0.0));
        TestEqual(TEXT("Out of reach across the map"), ArenaGhost->GetTowerAnchor_Implementation(), FVector(Near));
        ArenaGhost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(0.0, FMath::Sign(SpawnY) * 3300.0, 0.0));
        TestEqual(TEXT("Arena bounds reject placement beyond the wall"), ArenaGhost->GetTowerAnchor_Implementation(), FVector(Near));
    }

    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTGhostSurfaceTest, "VendingTower.Pawns.Ghost.Surfaces",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTGhostSurfaceTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World)) return false;

    const auto AddBox = [World](const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        AActor* Actor = World->SpawnActor<AActor>();
        UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Box->InitBoxExtent(Size * 0.5);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetWorldLocationAndRotation(Center, Rotation);
        Box->RegisterComponent();
        return Actor;
    };
    AddBox(FVector(0, 0, -10), FVector(10000, 10000, 20));
    // a wall with a narrow ledge half way up and another far too high
    AddBox(FVector(0, 0, 500), FVector(400, 20, 1000));
    AddBox(FVector(-100, 30, 240), FVector(150, 40, 20));
    AddBox(FVector(100, 30, 600), FVector(150, 40, 20));
    // a high roof
    AddBox(FVector(1000, 0, 225), FVector(500, 500, 450));
    // bumps and a slope
    AddBox(FVector(0, 1000, 0), FVector(20, 20, 60));
    AddBox(FVector(35, 1030, 0), FVector(20, 20, 40));
    AddBox(FVector(1000, 1000, 0), FVector(400, 400, 20), FRotator(30, 0, 0));
    // a gap the body does not fit into: 100 wide, tower 90
    AddBox(FVector(-1000, 1000, 200), FVector(20, 600, 400));
    AddBox(FVector(-880, 1000, 200), FVector(20, 600, 400));

    AVTGhostPawn* Ghost = World->SpawnActor<AVTGhostPawn>(FVector(0, 0, 900), FRotator::ZeroRotator);
    World->InitializeActorsForPlay(FURL());
    Ghost->DispatchBeginPlay();

    const auto Pick = [&](double X, double Y, double FromZ, FVector& Anchor)
    {
        FHitResult Hit;
        return Ghost->TraceFloor(FVector(X, Y, FromZ), FVector(X, Y, -50), Hit) && Ghost->ResolveAnchor(Hit, Anchor);
    };
    FVector Anchor;
    TestTrue(TEXT("Narrow ledge within a jump attack"), Pick(-100, 30, 400, Anchor));
    TestEqual(TEXT("Tower stands on the ledge"), Anchor.Z, 250.0, 0.5);
    TestTrue(TEXT("Tower clears the wall"), Anchor.Y >= 10.0 + 45.0 - 0.5);
    Ghost->SetActorLocation(FVector(100, 200, 90));
    Ghost->FeetLocation = FVector(100, 200, 0);
    TestTrue(TEXT("The low ledge is in reach from the ground"), Ghost->CanPlaceFrom(Anchor));
    TestFalse(TEXT("The high ledge is not"), Pick(100, 30, 800, Anchor) && Ghost->CanPlaceFrom(Anchor));
    TestTrue(TEXT("High roof"), Pick(1000, 0, 800, Anchor));
    Ghost->SetActorLocation(FVector(700, 0, 90));
    Ghost->FeetLocation = FVector(700, 0, 0);
    TestFalse(TEXT("High roof is out of reach from the ground"), Ghost->CanPlaceFrom(Anchor));
    Ghost->SetActorLocation(FVector(900, 0, 540));
    Ghost->FeetLocation = FVector(900, 0, 450);
    TestTrue(TEXT("Standing on the roof reaches it"), Ghost->CanPlaceFrom(Anchor));
    TestTrue(TEXT("Bumps"), Pick(0, 1000, 400, Anchor));
    TestEqual(TEXT("Tower rests on the highest bump"), Anchor.Z, 30.0, 0.5);
    TestTrue(TEXT("Slope"), Pick(1000, 1000, 400, Anchor));
    TestFalse(TEXT("Gap too narrow for the body"), Pick(-940, 1000, 300, Anchor));
    TestTrue(TEXT("Open ground"), Pick(0, -1000, 400, Anchor));
    TestEqual(TEXT("Open ground is used as picked"), Anchor, FVector(0, -1000, 0));

    World->DestroyWorld(false);
    return true;
}

// Run in the arena itself: UnrealEditor-Cmd <project> /Game/VendingTower/Maps/L_Arena -game -nullrhi
//   -ExecCmds="Automation RunTests VendingTower.Arena; Quit"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTArenaAnchorTest, "VendingTower.Arena.TowerSpots",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FVTArenaAnchorTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetMapName().EndsWith(TEXT("L_Arena")))
        {
            World = Context.World();
        }
    }
    if (!World)
    {
        AddInfo(TEXT("Skipped: L_Arena is not the running map"));
        return true;
    }
    AVTGhostPawn* Ghost = World->SpawnActor<AVTGhostPawn>(FVector(0, 0, 1200), FRotator::ZeroRotator);
    // every surface on a 50cm grid, from the top down
    int32 Surfaces = 0, Good = 0, NewGood = 0;
    double Slowest = 0.0;
    TMap<FString, FIntPoint> ByActor;
    for (double X = -3150; X <= 3150; X += 50)
    {
        for (double Y = -3150; Y <= 3150; Y += 50)
        {
            double Z = 1250;
            for (int32 Layer = 0; Layer < 8 && Z > 0; ++Layer)
            {
                FHitResult Hit;
                if (!Ghost->TraceFloor(FVector(X, Y, Z), FVector(X, Y, -50), Hit)) break;
                Z = Hit.ImpactPoint.Z - 15.0;
                if (Hit.bStartPenetrating || !Hit.GetActor() || Hit.ImpactNormal.Z < 0.6) continue;
                FVector Anchor;
                const double Start = FPlatformTime::Seconds();
                const bool bGood = Ghost->ResolveAnchor(Hit, Anchor);
                Slowest = FMath::Max(Slowest, FPlatformTime::Seconds() - Start);
                ++Surfaces;
                Good += bGood;
                const bool bTagged = Hit.GetActor()->ActorHasTag(TEXT("Buildable"));
                NewGood += bGood && !bTagged;
                FString Name = Hit.GetActor()->GetName();
                if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent()); Mesh && Mesh->GetStaticMesh() && !bTagged)
                {
                    Name = Mesh->GetStaticMesh()->GetName() + FString::Printf(TEXT(" z%d"), FMath::RoundToInt(Hit.ImpactPoint.Z / 50.0) * 50);
                }
                else if (bTagged)
                {
                    Name = TEXT("Buildable floors");
                }
                FIntPoint& Count = ByActor.FindOrAdd(Name);
                Count.X += bGood;
                ++Count.Y;
            }
        }
    }
    ByActor.KeySort(TLess<FString>());
    for (const auto& Row : ByActor)
    {
        UE_LOG(LogTemp, Display, TEXT("[VTSpots] %s: %d / %d"), *Row.Key, Row.Value.X, Row.Value.Y);
    }
    UE_LOG(LogTemp, Display, TEXT("[VTSpots] all %d / %d, on untagged surfaces %d, slowest check %.2f ms"), Good, Surfaces, NewGood, Slowest * 1000.0);
    TestTrue(TEXT("Towers can stand on props and ledges too"), NewGood > 0);
    Ghost->Destroy();
    return true;
}

#endif
