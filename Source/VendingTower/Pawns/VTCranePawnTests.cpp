#include "VTCranePawn.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VTPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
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
    TestEqual(TEXT("Base and one can"), Tower->GetTopZ(), 60.f);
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

#endif
