#include "VTGhostPawn.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../VTPlayerController.h"
#include "Components/BoxComponent.h"
#include "Engine/TriggerBox.h"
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

    const FVector Spawn(0.0, 0.0, 150.0);
    AVTGhostPawn* Ghost = World->SpawnActor<AVTGhostPawn>(Spawn, FRotator::ZeroRotator);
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
    TestEqual(TEXT("Spawn fallback"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    PC->SetGameplayPhase(EVTMatchPhase::Explore);
    Ghost->Server_SetAnchorCandidate_Implementation(Candidate);
    TestEqual(TEXT("Untagged floor rejected"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    Floor->Tags.Add(TEXT("Buildable"));
    Ghost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(2600.0, 0.0, 0.0));
    Ghost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(20.0, 30.0, 50.0));
    TestEqual(TEXT("Out-of-bounds and floating positions rejected"), IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost), Spawn);

    Surface->SetWorldRotation(FRotator(35.0, 0.0, 0.0));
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

        const FVector_NetQuantize10 FarSide(0.0, -SpawnY, 0.0);
        ArenaGhost->Server_SetAnchorCandidate_Implementation(FarSide);
        TestEqual(TEXT("Both arena starts can place across the center"), ArenaGhost->GetTowerAnchor_Implementation(), FVector(FarSide));

        ArenaGhost->Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10(0.0, 3300.0, 0.0));
        TestEqual(TEXT("Arena bounds reject placement beyond the wall"), ArenaGhost->GetTowerAnchor_Implementation(), FVector(FarSide));
    }

    World->DestroyWorld(false);
    return true;
}

#endif
