#include "VTItemRules.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VTStackItem.h"
#include "VTItemDebris.h"
#include "../VTAudio.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Sound/SoundWave.h"
#include "VTTower.h"
#include "../VTPlayerController.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/ScopeExit.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTItemLandingTest, "VendingTower.Items.LandingBoundaries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTItemLandingTest::RunTest(const FString& Parameters)
{
    struct FCase
    {
        float Offset;
        EVTLandingGrade Grade;
    };
    const FCase Cases[] = {
        {0.f, EVTLandingGrade::Perfect},
        {10.f, EVTLandingGrade::Perfect}, {10.01f, EVTLandingGrade::Good},
        {40.f, EVTLandingGrade::Good}, {40.01f, EVTLandingGrade::Risky},
        {50.f, EVTLandingGrade::Risky}, {50.01f, EVTLandingGrade::Miss}
    };
    for (const FCase& Case : Cases)
    {
        TestEqual(FString::Printf(TEXT("+%.2f cm on the base"), Case.Offset),
            VTItemRules::Grade(Case.Offset, 0.f, 100.f), Case.Grade);
        TestEqual(FString::Printf(TEXT("-%.2f cm on the base"), Case.Offset),
            VTItemRules::Grade(-Case.Offset, 0.f, 100.f), Case.Grade);
    }
    TestEqual(TEXT("Offset top item uses its own center and width"),
        VTItemRules::Grade(5.f, 25.f, 40.f), EVTLandingGrade::Risky);
    TestEqual(TEXT("Just beyond the offset top item"),
        VTItemRules::Grade(4.99f, 25.f, 40.f), EVTLandingGrade::Miss);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTItemWeightsTest, "VendingTower.Items.WeightBoundaries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTItemWeightsTest::RunTest(const FString& Parameters)
{
    TArray<FVTItemType> Types;
    for (const EVTItemKind Kind : VTItemRules::Kinds)
    {
        Types.Add(VTItemRules::DefaultType(Kind));
    }
    TestEqual(TEXT("First roll"), VTItemRules::SelectKind(Types, 0.0), EVTItemKind::Can);
    TestEqual(TEXT("Below 40 percent"), VTItemRules::SelectKind(Types, 0.399), EVTItemKind::Can);
    TestEqual(TEXT("At 40 percent"), VTItemRules::SelectKind(Types, 0.4), EVTItemKind::Snack);
    TestEqual(TEXT("Below 70 percent"), VTItemRules::SelectKind(Types, 0.699), EVTItemKind::Snack);
    TestEqual(TEXT("At 70 percent"), VTItemRules::SelectKind(Types, 0.7), EVTItemKind::PetBottle);
    TestEqual(TEXT("Below 90 percent"), VTItemRules::SelectKind(Types, 0.899), EVTItemKind::PetBottle);
    TestEqual(TEXT("At 90 percent"), VTItemRules::SelectKind(Types, 0.9), EVTItemKind::GlassBottle);
    TestEqual(TEXT("Upper endpoint"), VTItemRules::SelectKind(Types, 1.0), EVTItemKind::GlassBottle);
    Types[0].SpawnWeight = 0.f;
    TestEqual(TEXT("Zero weight skipped"), VTItemRules::SelectKind(Types, 0.0), EVTItemKind::Snack);
    for (FVTItemType& Type : Types) Type.SpawnWeight = 0.f;
    TestEqual(TEXT("All zero weights fall back to Can"), VTItemRules::SelectKind(Types, 0.5), EVTItemKind::Can);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTItemImpactTest, "VendingTower.Items.ImpactFeedback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTItemImpactTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Impact world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    World->InitializeActorsForPlay(FURL());
    AVTPlayerController* Owner = World->SpawnActor<AVTPlayerController>();
    AVTPlayerController* Attacker = World->SpawnActor<AVTPlayerController>();
    Owner->SetGameplayPhase(EVTMatchPhase::Stack);
    Attacker->SetGameplayPhase(EVTMatchPhase::Fight);
    FActorSpawnParameters Spawn;
    Spawn.Owner = Owner;
    AVTTower* Tower = World->SpawnActor<AVTTower>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Impact tower"), Tower)) return false;

    TSet<FName> SoundNames;
    for (EVTItemKind Kind : VTItemRules::Kinds)
    {
        for (FName Name : {VTAudio::ItemHitSound(Kind), VTAudio::ItemHitSound(Kind, true), VTAudio::ItemBreakSound(Kind)})
        {
            const FString Path = FString::Printf(TEXT("/Game/VendingTower/Audio/%s.%s"), *Name.ToString(), *Name.ToString());
            TestNotNull(TEXT("Material-specific sound loads"), LoadObject<USoundWave>(nullptr, *Path));
            SoundNames.Add(Name);
        }
        Tower->AddItem(Kind, 0.f, Tower->GetTopZ());
        AVTStackItem* Item = Tower->GetTopItem();
        if (!TestNotNull(TEXT("Target item"), Item)) return false;
        if (!Item->HasActorBegunPlay()) Item->DispatchBeginPlay();
        UStaticMeshComponent* Mesh = Item->FindComponentByClass<UStaticMeshComponent>();
        UBoxComponent* Box = Item->FindComponentByClass<UBoxComponent>();
        const FTransform Rest = Mesh->GetComponentTransform();
        const FTransform Collision = Box->GetComponentTransform();
        const float Height = Tower->GetTopZ();
        for (int32 Count : {5, 9, 15})
        {
            Tower->ApplyDamageToTop(Count == 15 ? 1000.f : 1.f, Attacker, Count == 9);
            if (Count != 15)
            {
                TestFalse(TEXT("Visible mesh recoils"), Mesh->GetComponentTransform().Equals(Rest));
                TestTrue(TEXT("Collision stays fixed"), Box->GetComponentTransform().Equals(Collision));
                TestEqual(TEXT("Impact preserves stack height"), Tower->GetTopZ(), Height);
                Item->Tick(.3f);
                TestTrue(TEXT("Returns to rest"), Mesh->GetComponentTransform().Equals(Rest));
                TestFalse(TEXT("Idle mesh stops ticking"), Item->IsActorTickEnabled());
            }
            int32 Bursts = 0;
            for (TActorIterator<AVTItemDebris> It(World); It; ++It)
            {
                ++Bursts;
                auto* Pieces = It->FindComponentByClass<UInstancedStaticMeshComponent>();
                TestEqual(TEXT("Chip count matches impact"), Pieces->GetInstanceCount(), Count);
                TestFalse(TEXT("No chip collision"), Pieces->IsCollisionEnabled());
                It->Tick(.05f);
                It->Tick(2.f);
            }
            TestEqual(TEXT("One burst per impact"), Bursts, 1);
        }
        TestNull(TEXT("Break removes target"), Tower->GetTopItem());
    }
    TestEqual(TEXT("Four sets of impact, heavy and break sounds"), SoundNames.Num(), 12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTTowerStateTest, "VendingTower.Items.TowerState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTTowerStateTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };

    AVTPlayerController* Owner = World->SpawnActor<AVTPlayerController>();
    AVTPlayerController* Opponent = World->SpawnActor<AVTPlayerController>();
    FActorSpawnParameters Params;
    Params.Owner = Owner;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AVTTower* Tower = World->SpawnActor<AVTTower>(FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, Params);
    if (!TestNotNull(TEXT("Owner controller"), Owner) || !TestNotNull(TEXT("Opponent controller"), Opponent) ||
        !TestNotNull(TEXT("Tower"), Tower))
    {
        return false;
    }

    TestEqual(TEXT("Empty tower top includes base"), Tower->GetTopZ(), 110.f);
    Tower->AddItem(EVTItemKind::Can, 10.f, 350.f);
    TestNull(TEXT("Drop outside Stack phase"), Tower->GetTopItem());

    Owner->SetGameplayPhase(EVTMatchPhase::Stack);
    Tower->AddItem(EVTItemKind::Can, 10.f, 350.f);
    AVTStackItem* Can = Tower->GetTopItem();
    if (TestNotNull(TEXT("Can landed"), Can))
    {
        TestTrue(TEXT("Item is owned by the tower"), Can->GetOwner() == Tower);
        TestEqual(TEXT("Perfect Can HP"), Can->GetCurrentHP(), 45.f);
        TestEqual(TEXT("Can height"), Tower->GetTopZ(), 135.f);
        Tower->AddItem(EVTItemKind::Snack, -0.01f, 400.f);
        TestTrue(TEXT("Miss preserves the top item"), Tower->GetTopItem() == Can);
        TestEqual(TEXT("Miss preserves the height"), Tower->GetTopZ(), 135.f);

        Tower->AddItem(EVTItemKind::Snack, 0.f, 400.f);
        if (AVTStackItem* Snack = Tower->GetTopItem(); TestTrue(TEXT("Snack now on top"), Snack && Snack != Can))
        {
            TestEqual(TEXT("Risky Snack HP"), Snack->GetMaxHP(), 15.f);
            TestEqual(TEXT("Height with both items"), Tower->GetTopZ(), 147.5f);
            Tower->ApplyDamageToTop(15.f, Opponent);
            TestEqual(TEXT("Damage outside Fight phase"), Snack->GetCurrentHP(), 15.f);
            Owner->SetGameplayPhase(EVTMatchPhase::Fight);
            Opponent->SetGameplayPhase(EVTMatchPhase::Fight);
            Tower->ApplyDamageToTop(15.f, Owner);
            TestEqual(TEXT("Self damage ignored"), Snack->GetCurrentHP(), 15.f);
            Tower->ApplyDamageToTop(0.f, Opponent);
            Tower->ApplyDamageToTop(-10.f, Opponent);
            TestEqual(TEXT("Nonpositive damage ignored"), Snack->GetCurrentHP(), 15.f);
            Tower->ApplyDamageToTop(10.f, Opponent);
            TestEqual(TEXT("Only top HP reduced"), Snack->GetCurrentHP(), 5.f);
            TestEqual(TEXT("Lower HP untouched"), Can->GetCurrentHP(), 45.f);
            Tower->ApplyDamageToTop(5.f, Opponent);
            TestTrue(TEXT("Exactly zero HP removes top item"), Tower->GetTopItem() == Can);
            TestEqual(TEXT("Height after destruction"), Tower->GetTopZ(), 135.f);
            Tower->ApplyDamageToTop(100.f, Opponent);
            TestNull(TEXT("Overkill removes only the item present"), Tower->GetTopItem());
            TestEqual(TEXT("Height after final item"), Tower->GetTopZ(), 110.f);
        }
    }
    return true;
}

#endif
