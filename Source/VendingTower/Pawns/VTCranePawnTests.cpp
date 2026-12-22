#include "VTCranePawn.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VTPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTCraneDropTest, "VendingTower.Pawns.Crane.DropAndReload",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTCraneDropTest::RunTest(const FString& Parameters)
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

    auto* PC = World->SpawnActor<AVTPlayerController>();
    auto* Other = World->SpawnActor<AVTPlayerController>();
    auto* Crane = World->SpawnActor<AVTCranePawn>();
    auto* Tower = World->SpawnActor<AVTTower>();
    if (!TestTrue(TEXT("Spawned actors"), PC && Other && Crane && Tower)) return false;
    PC->Possess(Crane);
    Tower->SetOwner(PC);
    Crane->SetTower(Tower);
    Crane->Reload();
    Crane->Server_Drop(0.f);
    TestTrue(TEXT("Waiting phase keeps item ready"), Crane->bCanDrop);
    TestNull(TEXT("No early landing"), Tower->GetTopItem());

    PC->SetGameplayPhase(EVTMatchPhase::Stack);
    Tower->SetOwner(Other);
    Crane->Server_Drop(0.f);
    TestTrue(TEXT("Foreign tower cannot consume drop"), Crane->bCanDrop);
    Tower->SetOwner(PC);
    Crane->NextItemKind = EVTItemKind::Can;
    Crane->Server_Drop(0.f);
    AVTStackItem* First = Tower->GetTopItem();
    if (!TestNotNull(TEXT("Centered drop landed"), First)) return false;
    TestEqual(TEXT("Perfect HP"), First->GetCurrentHP(), 45.f);
    TestEqual(TEXT("Base and one can"), Tower->GetTopZ(), 35.f);
    TestFalse(TEXT("Drop starts cooldown"), Crane->bCanDrop);
    TestTrue(TEXT("Server schedules reload"), FMath::IsNearlyEqual(
        World->GetTimerManager().GetTimerRate(Crane->ReloadTimer), 0.8f));
    Crane->Server_Drop(0.f);
    TestTrue(TEXT("No second drop during cooldown"), First == Tower->GetTopItem());

    World->GetTimerManager().ClearTimer(Crane->ReloadTimer);
    Crane->Reload();
    TestTrue(TEXT("Ready again"), Crane->bCanDrop);
    Crane->Server_Drop(60.f);
    TestTrue(TEXT("Miss preserves the existing stack"), First == Tower->GetTopItem());
    TestFalse(TEXT("Miss also consumes a drop"), Crane->bCanDrop);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTCraneOcclusionTest, "VendingTower.Pawns.Crane.LocalDropOcclusion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTCraneOcclusionTest::RunTest(const FString& Parameters)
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

    auto* PC = World->SpawnActor<AVTPlayerController>();
    auto* OtherPC = World->SpawnActor<AVTPlayerController>();
    auto* Crane = World->SpawnActor<AVTCranePawn>();
    auto* Tower = World->SpawnActor<AVTTower>();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!TestTrue(TEXT("Spawned test actors and loaded mesh"), PC && OtherPC && Crane && Tower && Cube)) return false;
    PC->Possess(Crane);
    PC->SetViewTarget(Crane);
    PC->SetGameplayPhase(EVTMatchPhase::Stack);
    OtherPC->SetGameplayPhase(EVTMatchPhase::Stack);
    OtherPC->SetViewTarget(Crane);
    Tower->SetOwner(PC);
    Crane->SetTower(Tower);
    Crane->Reload();
    Crane->SwingOffset = 60.f;

    const FVector View(-500.0, 0.0, 50.0);
    const auto SpawnMesh = [&](const FVector& Location)
    {
        AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
        UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetWorldScale3D(FVector(0.2));
        Mesh->SetStaticMesh(Cube);
        Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        return Mesh;
    };
    UStaticMeshComponent* Near = SpawnMesh(FVector(-320.0, 0.0, 35.0));
    UStaticMeshComponent* Far = SpawnMesh(FVector(-200.0, 0.0, 26.0));
    UStaticMeshComponent* AtSide = SpawnMesh(FVector(-100.0, 600.0, 18.0));   // at the edge of the screen
    UStaticMeshComponent* Outside = SpawnMesh(FVector(-200.0, -900.0, 26.0));
    UStaticMeshComponent* Behind = SpawnMesh(FVector(100.0, 0.0, 10.0));
    UStaticMeshComponent* Prop = SpawnMesh(FVector(-245.0, 0.0, 30.0));
    Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    UStaticMeshComponent* Ground = SpawnMesh(FVector(-260.0, 0.0, 2.0));
    Ground->SetWorldScale3D(FVector(0.3, 0.3, 0.02));
    Ground->GetOwner()->Tags.Add(TEXT("Buildable"));
    UStaticMeshComponent* Awning = SpawnMesh(FVector(-260.0, 0.0, 29.0));
    Awning->SetWorldScale3D(FVector(0.3, 0.3, 0.02));
    Awning->GetOwner()->Tags.Add(TEXT("Buildable"));
    UStaticMeshComponent* WallArt = SpawnMesh(FVector::ZeroVector);
    UStaticMesh* WallAsset = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/VendingTower/Maps/Art/Surfaces/SM_VT_Arena_Wall.SM_VT_Arena_Wall"));
    UMaterialInterface* WallProxyMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/VendingTower/Maps/Blockout/MI_VT_Blockout_Wall.MI_VT_Blockout_Wall"));
    if (!TestTrue(TEXT("Loaded arena wall art and its proxy material"), WallAsset && WallProxyMaterial)) return false;
    WallArt->SetStaticMesh(WallAsset);
    WallArt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const FVector WallCenter(-160.0, 0.0, 23.0);
    const FBoxSphereBounds WallBounds = WallAsset->GetBounds();
    const FVector WallScale = FVector(12.0) / WallBounds.BoxExtent;
    WallArt->SetWorldScale3D(WallScale);
    WallArt->SetWorldLocation(WallCenter - WallBounds.Origin * WallScale);
    UStaticMeshComponent* WallProxy = SpawnMesh(FVector(200.0, 0.0, 23.0));
    WallProxy->SetMaterial(0, WallProxyMaterial);
    WallProxy->SetVisibility(false);

    TSet<FPrimitiveComponentId> Hidden;
    PC->BuildHiddenComponentList(View, Hidden);
    TestFalse(TEXT("A controller without a local player does not hide obstacles"),
        Hidden.Contains(Near->GetPrimitiveSceneId()));

    PC->Player = NewObject<ULocalPlayer>(GEngine);
    OtherPC->Player = NewObject<ULocalPlayer>(GEngine);
    const auto BuildView = [&](AVTPlayerController* Controller)
    {
        Hidden.Reset();
        Controller->BuildHiddenComponentList(View, Hidden);
    };

    BuildView(PC);
    TestTrue(TEXT("Everything in front of the tower is hidden in the crane view"),
        Hidden.Contains(Near->GetPrimitiveSceneId()) && Hidden.Contains(Far->GetPrimitiveSceneId()));
    TestTrue(TEXT("Also what only shows at the side"), Hidden.Contains(AtSide->GetPrimitiveSceneId()));
    TestTrue(TEXT("A separate collisionless prop clears the view"), Hidden.Contains(Prop->GetPrimitiveSceneId()));
    TestFalse(TEXT("Buildable ground remains visible"), Hidden.Contains(Ground->GetPrimitiveSceneId()));
    TestTrue(TEXT("A flat buildable awning is not ground"), Hidden.Contains(Awning->GetPrimitiveSceneId()));
    TestFalse(TEXT("Merged wall bounds alone do not clear arena art"), Hidden.Contains(WallArt->GetPrimitiveSceneId()));
    TestFalse(TEXT("Objects outside the view and behind the tower stay visible"),
        Hidden.Contains(Outside->GetPrimitiveSceneId()) || Hidden.Contains(Behind->GetPrimitiveSceneId()));
    TestTrue(TEXT("Rendering flags and collision remain intact"), Near->IsVisible()
        && !Near->GetOwner()->IsHidden() && Near->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);

    BuildView(OtherPC);
    TestFalse(TEXT("A second local view watching the crane keeps its obstacles visible"),
        Hidden.Contains(Near->GetPrimitiveSceneId()));

    WallProxy->SetWorldLocation(WallCenter);
    BuildView(PC);
    TestTrue(TEXT("A hidden blockout proxy clears the corresponding arena art"),
        Hidden.Contains(WallArt->GetPrimitiveSceneId()));
    WallProxy->GetOwner()->Tags.Add(TEXT("Buildable"));
    BuildView(PC);
    TestTrue(TEXT("A tall buildable proxy (a building with a usable roof) still clears its arena art"),
        Hidden.Contains(WallArt->GetPrimitiveSceneId()));
    WallProxy->GetOwner()->Tags.Reset();
    WallProxy->SetWorldLocation(FVector(200.0, 0.0, 23.0));
    BuildView(PC);
    TestFalse(TEXT("Arena art returns when its proxy is behind the tower"), Hidden.Contains(WallArt->GetPrimitiveSceneId()));
    WallProxy->SetWorldLocation(FVector(0.0, 0.0, -10.0));   // its top is right at the tower's foot
    BuildView(PC);
    TestFalse(TEXT("The roof the tower stands on stays"), Hidden.Contains(WallArt->GetPrimitiveSceneId()));

    Near->SetWorldLocation(FVector(-320.0, -900.0, 35.0));
    BuildView(PC);
    TestFalse(TEXT("A blocker becomes visible as soon as it leaves the view"),
        Hidden.Contains(Near->GetPrimitiveSceneId()));
    TestTrue(TEXT("The remaining blocker still clears"), Hidden.Contains(Far->GetPrimitiveSceneId()));

    // A can that misses falls in front of the owner's eyes, and only theirs.
    const auto FindMissed = [&]() -> const UPrimitiveComponent*
    {
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(It->GetRootComponent());
            if (Mesh && Mesh->IsSimulatingPhysics()) return Mesh;
        }
        return nullptr;
    };
    Tower->DispatchBeginPlay();
    Tower->MulticastShowMiss(EVTItemKind::Can, FVector(0.0, 60.0, 150.0), 1.f);
    const UPrimitiveComponent* Missed = FindMissed();
    if (TestNotNull(TEXT("A missed can falls"), Missed))
    {
        BuildView(PC);
        TestFalse(TEXT("The owner sees the missed can fall"), Hidden.Contains(Missed->GetPrimitiveSceneId()));
        BuildView(OtherPC);
        TestTrue(TEXT("Nobody else sees it while stacking"), Hidden.Contains(Missed->GetPrimitiveSceneId()));
        BuildView(PC);
    }

    Crane->bCanDrop = false;
    BuildView(PC);
    TestTrue(TEXT("Nothing pops back during reload"), Hidden.Contains(AtSide->GetPrimitiveSceneId()));
    TestTrue(TEXT("Support remains visible during reload"), Hidden.Contains(Far->GetPrimitiveSceneId()));

    PC->SetViewTarget(Tower);
    BuildView(PC);
    TestFalse(TEXT("Changing view restores the obstacle"), Hidden.Contains(Far->GetPrimitiveSceneId()));
    PC->SetViewTarget(Crane);
    PC->SetGameplayPhase(EVTMatchPhase::Fight);
    PC->HiddenPrimitiveComponents.Add(Outside);
    BuildView(PC);
    TestFalse(TEXT("Leaving stacking restores the obstacle"), Hidden.Contains(Far->GetPrimitiveSceneId()));
    TestTrue(TEXT("Unrelated per-view hiding is preserved"), Hidden.Contains(Outside->GetPrimitiveSceneId()));

    PC->SetGameplayPhase(EVTMatchPhase::Stack);
    PC->UnPossess();
    PC->SetViewTarget(Crane);
    BuildView(PC);
    TestFalse(TEXT("Unpossessing restores the obstacle even while watching the crane"),
        Hidden.Contains(Far->GetPrimitiveSceneId()));
    return true;
}

#endif
