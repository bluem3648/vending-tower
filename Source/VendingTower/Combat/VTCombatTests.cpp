#if WITH_DEV_AUTOMATION_TESTS

#include "VTVendingCharacter.h"
#include "VTSkillActors.h"
#include "../VTPlayerController.h"
#include "../VTGameMode.h"
#include "../VTGameState.h"
#include "../VTPlayerState.h"
#include "../VTPauseMenuWidget.h"
#include "../Items/VTTower.h"
#include "../Items/VTStackItem.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Texture.h"
#include "Sound/SoundWave.h"
#include "Camera/CameraTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTImpactProfileTest, "VendingTower.Combat.ImpactProfiles",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTImpactProfileTest::RunTest(const FString& Parameters)
{
    const EVTHitWord Expected[] = { EVTHitWord::Pow, EVTHitWord::Bam, EVTHitWord::Wham, EVTHitWord::Kaboom };
    for (uint8 Stage = 0; Stage < 4; ++Stage)
    {
        const auto& Combo = VTImpact::Get(VTImpact::Select(false, Stage));
        TestEqual(TEXT("Combo word"), Combo.Word, Expected[Stage]);
        TestEqual(TEXT("Standalone kick ignores previous combo"), VTImpact::Select(true, Stage), EVTImpact::Kick);
    }
    TestEqual(TEXT("Standalone kick shows WHAM"), VTImpact::Get(EVTImpact::Kick).Word, EVTHitWord::Wham);
    TestTrue(TEXT("Standalone kick is stronger than front kick"),
        VTImpact::Get(EVTImpact::Kick).TargetDegrees > VTImpact::Get(EVTImpact::FrontKick).TargetDegrees);
    TestEqual(TEXT("Block keeps defender camera stable"), VTImpact::Get(EVTImpact::Guard).TargetDegrees, 0.f);
    for (const auto& Profile : VTImpact::Profiles)
    {
        const FString Path = FString::Printf(TEXT("/Game/VendingTower/Audio/%s.%s"), Profile.Sound, Profile.Sound);
        TestNotNull(TEXT("Impact sound loads"), LoadObject<USoundWave>(nullptr, *Path));
        TestTrue(TEXT("Single impulse peaks within 20ms"), VTImpact::Pulse(.02f, Profile.RecoilSeconds) > .9f);
        const float Rebound = VTImpact::Pulse(Profile.RecoilSeconds * .59f, Profile.RecoilSeconds);
        if (Profile.Word == EVTHitWord::Block)
            TestTrue(TEXT("Guard has no reverse shake"), Rebound >= 0.f);
        else
            TestTrue(TEXT("Impact has a smaller reverse shake"), Rebound < 0.f && Rebound > -.3f);
        TestEqual(TEXT("No residual camera shift"), VTImpact::Pulse(Profile.RecoilSeconds, Profile.RecoilSeconds), 0.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTPracticeDummyTest, "VendingTower.Combat.SoloPracticeDummy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTPracticeDummyTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Practice world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    World->InitializeActorsForPlay(FURL());
    AVTGameMode* Mode = World->SpawnActor<AVTGameMode>();
    AVTGameState* State = World->SpawnActor<AVTGameState>();
    Mode->GameState = State;
    World->SetGameState(State);
    AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
    AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
    PC->PlayerState = PS;
    PS->SetOwner(PC);
    State->PlayerArray.AddUnique(PS);

    const auto FindDummy = [World]()
    {
        for (TActorIterator<AVTVendingCharacter> It(World); It; ++It)
        {
            if (It->IsPracticeDummy()) return *It;
        }
        return static_cast<AVTVendingCharacter*>(nullptr);
    };

    Mode->PlayersToStart = 1;
    Mode->SkipPhase();
    Mode->SkipPhase();
    TestNull(TEXT("No target during stacking"), FindDummy());
    const int32 PlayerCount = State->PlayerArray.Num();
    Mode->SkipPhase();
    AVTVendingCharacter* Dummy = FindDummy();
    AVTVendingCharacter* Player = Cast<AVTVendingCharacter>(PC->GetPawn());
    if (!TestNotNull(TEXT("Solo target"), Dummy) || !TestNotNull(TEXT("Player"), Player)) return false;
    TestEqual(TEXT("No dummy on scoreboard"), State->PlayerArray.Num(), PlayerCount);
    TestNull(TEXT("Target has no controller"), Dummy->GetController());
    const FVector Start = Dummy->GetActorLocation();
    AVTTower* SoloStack = nullptr;
    for (TActorIterator<AVTTower> It(World); It; ++It)
    {
        if (It->IsPracticeStack()) SoloStack = *It;
    }
    if (!TestNotNull(TEXT("Solo stack alongside dummy"), SoloStack)) return false;
    TestEqual(TEXT("Five cans in solo"), SoloStack->GetItemCount(), 5);
    TestTrue(TEXT("Solo targets are opposite"), (Start + SoloStack->GetActorLocation()).Size2D() < .01);
    TestTrue(TEXT("On plaza outside fountain"), Start.Size2D() > 300.f && Start.Size2D() < 500.f);
    Player->SetActorLocationAndRotation(Start - FVector(130, 0, 0), FRotator::ZeroRotator);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    for (EVTAttackType Type : {EVTAttackType::Punch, EVTAttackType::Kick})
    {
        Player->ServerAttack(Type);
        Player->ResolvePendingHit();
        TestTrue(TEXT("Dummy reacts to attacks"), Dummy->IsHitStunned());
        TestNotNull(TEXT("Dummy shows impact overlay"), Dummy->GetMesh()->GetOverlayMaterial());
        TestFalse(TEXT("No knockback queued"), Dummy->GetCharacterMovement()->HandlePendingLaunch());
        TestTrue(TEXT("Dummy remains fixed"), Dummy->GetActorLocation().Equals(Start)
            && Dummy->GetCharacterMovement()->MovementMode == MOVE_None);
    }
    int32 Popups = 0;
    for (TActorIterator<AVTHitPopup> It(World); It; ++It) ++Popups;
    TestEqual(TEXT("Punch and kick both produce feedback"), Popups, 2);
    Mode->SkipPhase();
    TestNull(TEXT("Target removed at result"), FindDummy());
    TestFalse(TEXT("Solo stack removed at result"), IsValid(SoloStack));
    Mode->ReturnToRoom();
    Mode->PlayersToStart = 2;
    Mode->SkipPhase();
    Mode->SkipPhase();
    Mode->SkipPhase();
    TestNull(TEXT("A two-player room with one player is not solo practice"), FindDummy());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTPracticeStackTest, "VendingTower.Combat.DuelPracticeStack",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTPracticeStackTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Duel world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    World->InitializeActorsForPlay(FURL());
    AVTGameMode* Mode = World->SpawnActor<AVTGameMode>();
    AVTGameState* State = World->SpawnActor<AVTGameState>();
    Mode->GameState = State;
    World->SetGameState(State);
    TArray<AVTPlayerController*> Players;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
        AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
        PC->PlayerState = PS;
        PS->SetOwner(PC);
        State->PlayerArray.AddUnique(PS);
        Players.Add(PC);
    }
    Mode->SkipPhase();
    Mode->SkipPhase();
    for (TActorIterator<AVTTower> It(World); It; ++It) It->AddItem(EVTItemKind::Snack, 0.f, 200.f);
    Mode->SkipPhase();
    for (TActorIterator<AVTTower> It(World); It; ++It)
    {
        TestFalse(TEXT("Multiplayer rooms get no practice stack"), It->IsPracticeStack());
    }
    for (TActorIterator<AVTVendingCharacter> It(World); It; ++It)
    {
        TestFalse(TEXT("Multiplayer rooms get no practice dummy"), It->IsPracticeDummy());
    }
    // the rest checks the targets themselves: place them by hand
    Mode->SpawnPracticeTargets();
    AVTTower* Stack = nullptr;
    for (TActorIterator<AVTTower> It(World); It; ++It)
    {
        if (!It->IsPracticeStack()) continue;
        TestNull(TEXT("Only one neutral stack"), Stack);
        Stack = *It;
    }
    if (!TestNotNull(TEXT("Practice stack in duel"), Stack)) return false;
    TestEqual(TEXT("Five cans"), Stack->GetItemCount(), 5);
    AVTVendingCharacter* Dummy = nullptr;
    for (TActorIterator<AVTVendingCharacter> It(World); It; ++It)
    {
        if (It->IsPracticeDummy()) Dummy = *It;
    }
    if (!TestNotNull(TEXT("Duel dummy alongside stack"), Dummy)) return false;
    TestTrue(TEXT("Duel targets are opposite"), (Dummy->GetActorLocation() + Stack->GetActorLocation()).Size2D() < .01);
    if (!TestNotNull(TEXT("Top can"), Stack->GetTopItem())) return false;
    TestEqual(TEXT("Perfect can HP"), Stack->GetTopItem()->GetMaxHP(), 45.f);
    for (int32 Index = 0; Index < Players.Num(); ++Index)
    {
        auto* Player = Cast<AVTVendingCharacter>(Players[Index]->GetPawn());
        if (!TestNotNull(TEXT("Duel character"), Player)) return false;
        Player->SetActorLocationAndRotation(Stack->GetActorLocation() + FVector(Index ? 130 : -130, 0, 90),
            FRotator(0, Index ? 180 : 0, 0));
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Player->ServerAttack(EVTAttackType::Punch);
        Player->ResolvePendingHit();
        TestEqual(TEXT("Tower hits leave the camera still"), Player->RecoilDuration, 0.f);
        TestEqual(TEXT("One hit per player, even through multiple cans"),
            Stack->GetTopItem()->GetCurrentHP(), Index ? 25.f : 35.f);
    }
    auto* Skilled = Cast<AVTVendingCharacter>(Players[0]->GetPawn());
    TestTrue(TEXT("Skills hit towers"), Skilled->HitTowerWithSkill(Stack, Skilled->DashDamage));
    TestEqual(TEXT("Skill damage goes to the top can"), Stack->GetTopItem()->GetCurrentHP(), 25.f - Skilled->DashDamage);
    AVTTower* OwnTower = nullptr;
    for (TActorIterator<AVTTower> It(World); It; ++It)
    {
        if (It->GetOwner() == Players[0]) OwnTower = *It;
    }
    TestFalse(TEXT("Skills spare my own tower"), Skilled->HitTowerWithSkill(OwnTower, Skilled->DashDamage));
    // dash into the stack: the damaged top can breaks, and only once
    Skilled->SetActorLocationAndRotation(Stack->GetActorLocation() + FVector(-120, 0, 91), FRotator::ZeroRotator);
    Skilled->DashDir = FVector::ForwardVector;
    Skilled->DashUntil = World->GetTimeSeconds() + 1.0;
    Skilled->bDashing = true;
    Skilled->UpdateSkills(.016f);
    TestEqual(TEXT("Dash breaks the damaged top can"), Stack->GetItemCount(), 4);
    TestFalse(TEXT("Hitting a tower ends the dash"), Skilled->bDashing);
    Skilled->UpdateSkills(.016f);
    TestEqual(TEXT("One dash, one hit"), Stack->GetTopItem()->GetCurrentHP(), 45.f);
    // a thrown item
    FActorSpawnParameters ThrowSpawn;
    ThrowSpawn.Owner = Skilled;
    ThrowSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Thrown = World->SpawnActor<AVTThrownItem>(Stack->GetActorLocation() + FVector(-300, 0, 60), FRotator::ZeroRotator, ThrowSpawn);
    if (!TestNotNull(TEXT("Thrown item"), Thrown)) return false;
    Thrown->Launch(FVector(2700, 0, 0), Skilled->ThrowDamage);
    // projectiles do not fly by themselves in this world: sweep it, so the real collision still decides the hit
    Thrown->SetActorLocation(Stack->GetActorLocation() + FVector(100, 0, 60), true);
    TestEqual(TEXT("Thrown item damages the top can"), Stack->GetTopItem()->GetCurrentHP(), 45.f - Skilled->ThrowDamage);
    for (int32 Remaining = 3; Remaining >= 0; --Remaining)
    {
        Stack->ApplyDamageToTop(100.f, Players[0]);
        TestEqual(TEXT("One can breaks"), Stack->GetItemCount(), Remaining);
        if (Remaining && Stack->GetTopItem())
            TestEqual(TEXT("Next can has full HP"), Stack->GetTopItem()->GetCurrentHP(), 45.f);
    }
    TestEqual(TEXT("Neutral collapse does not end duel"), State->CurrentPhase, EVTMatchPhase::Fight);
    TestNull(TEXT("No winner"), State->WinnerPlayerState.Get());
    Mode->SkipPhase();
    TestFalse(TEXT("Stack removed at result"), IsValid(Stack));
    TestFalse(TEXT("Duel dummy removed at result"), IsValid(Dummy));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTCombatFallbackTest, "VendingTower.Combat.FallbackAndResult",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTCombatFallbackTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    // AActor::ProcessEvent skips the ServerAttack RPC in an uninitialized test world.
    World->InitializeActorsForPlay(FURL());

    AVTPlayerController* AttackerPC = World->SpawnActor<AVTPlayerController>();
    AVTPlayerController* DefenderPC = World->SpawnActor<AVTPlayerController>();
    AVTVendingCharacter* Attacker = World->SpawnActor<AVTVendingCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
    AVTVendingCharacter* Defender = World->SpawnActor<AVTVendingCharacter>(FVector(130.f, 0.f, 0.f), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Attacker controller"), AttackerPC)
        || !TestNotNull(TEXT("Defender controller"), DefenderPC)
        || !TestNotNull(TEXT("Attacker character"), Attacker)
        || !TestNotNull(TEXT("Defender character"), Defender))
    {
        return false;
    }

    AttackerPC->Possess(Attacker);
    DefenderPC->Possess(Defender);
    Attacker->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Attacker->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Waiting phase rejects attack"), Attacker->PendingAttacker.IsValid());

    // Reach: a punch lands with a small gap between the bodies, not across the street.
    for (const TPair<float, bool>& Case : { TPair<float, bool>(245.f, true), TPair<float, bool>(275.f, false) })
    {
        AVTPlayerController* FarPC = World->SpawnActor<AVTPlayerController>();
        AVTPlayerController* VictimPC = World->SpawnActor<AVTPlayerController>();
        AVTVendingCharacter* Far = World->SpawnActor<AVTVendingCharacter>(FVector(0.f, 5000.f, 0.f), FRotator::ZeroRotator);
        AVTVendingCharacter* Victim = World->SpawnActor<AVTVendingCharacter>(FVector(Case.Key, 5000.f, 0.f), FRotator::ZeroRotator);
        FarPC->Possess(Far);
        VictimPC->Possess(Victim);
        VictimPC->SetGameplayPhase(EVTMatchPhase::Fight);
        FarPC->SetGameplayPhase(EVTMatchPhase::Fight);
        const float Before = Victim->GetHealth();
        Far->DoHitTrace(Far->Punch, FarPC);
        TestEqual(*FString::Printf(TEXT("Punch at %.0f cm"), Case.Key), Victim->GetHealth() < Before, Case.Value);
        for (AActor* Actor : TArray<AActor*>{ Far, Victim, FarPC, VictimPC }) Actor->Destroy();
        for (TActorIterator<AVTHitPopup> It(World); It; ++It) It->Destroy();   // the popup count is checked below
    }

    // Both cans intersect the same punch sweep. Only the upper one should take damage.
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Stack);
    FActorSpawnParameters Spawn;
    Spawn.Owner = DefenderPC;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AVTTower* Target = World->SpawnActor<AVTTower>(FVector(100.f, 30.f, -60.f), FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Defender tower"), Target)) return false;
    Target->AddItem(EVTItemKind::Can, 0.f, 250.f);
    AVTStackItem* Lower = Target->GetTopItem();
    Target->AddItem(EVTItemKind::Can, 0.f, 300.f);
    AVTStackItem* Upper = Target->GetTopItem();
    if (!TestTrue(TEXT("Two distinct cans"), Lower && Upper && Lower != Upper)) return false;

    AttackerPC->SetGameplayPhase(EVTMatchPhase::Fight);
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Fight);
    // The isolated world has no LocalPlayer or NetDriver. Simulate both owning views.
    AttackerPC->SetAsLocalPlayerController();
    DefenderPC->SetAsLocalPlayerController();
    AttackerPC->SetViewTarget(Attacker);
    DefenderPC->SetViewTarget(Defender);
    Attacker->ServerAttack(EVTAttackType::Punch);
    TestTrue(TEXT("Missing montage schedules timer"), World->GetTimerManager().TimerExists(Attacker->FallbackHitTimer));
    // 아트 콤보가 있으면 1단(왼손 잽)의 타격 시점, 없으면 FallbackHitDelay
    const float ExpectedDelay = Attacker->ComboAnims.Num() > 0 && Attacker->ComboHitTimes.Num() > 0
        ? Attacker->ComboHitTimes[0] : Attacker->FallbackHitDelay;
    TestTrue(TEXT("Fallback delay matches the first combo hit time"),
        FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRate(Attacker->FallbackHitTimer), ExpectedDelay));
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("A second attack cannot replace the pending hit"), Attacker->PendingAttack == EVTAttackType::Punch);

    // Invoke the timer callback explicitly so this synchronous test does not depend on frame ticks.
    UVTVendingMovementComponent* DefenderMovement = CastChecked<UVTVendingMovementComponent>(Defender->GetCharacterMovement());
    const FInputActionValue MoveSideways(FVector2D(1.f, 0.f));
    Defender->Move(MoveSideways);
    TestFalse(TEXT("Movement is accepted before impact"), Defender->GetPendingMovementInputVector().IsNearlyZero());
    Defender->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("Defender has an attack pending before impact"), Defender->PendingAttacker.IsValid());
    TestFalse(TEXT("Defender is not stunned before impact"), Defender->IsHitStunned());
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Multi-hit sweep damages top once"), Upper->GetCurrentHP(), 35.f);
    TestEqual(TEXT("Bottom can is untouched"), Lower->GetCurrentHP(), 45.f);
    TestTrue(TEXT("Punch launches the opponent"), DefenderMovement->HandlePendingLaunch());
    TestTrue(TEXT("Punch launch uses 300 forward and 100 up"),
        DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f)));
    const auto HasPopup = [World](FName TextureName)
    {
        for (TActorIterator<AVTHitPopup> It(World); It; ++It)
        {
            const auto* Card = It->FindComponentByClass<UStaticMeshComponent>();
            auto* Material = Card ? Cast<UMaterialInstanceDynamic>(Card->GetMaterial(0)) : nullptr;
            const UTexture* Texture = Material ? Material->K2_GetTextureParameterValue(TEXT("Tex")) : nullptr;
            if (Texture && Texture->GetFName() == TextureName) return true;
        }
        return false;
    };
    Attacker->ResolvePendingHit();
    int32 PopupCount = 0;
    for (TActorIterator<AVTHitPopup> It(World); It; ++It) ++PopupCount;
    TestEqual(TEXT("Repeated resolution produces only one popup"), PopupCount, 1);
    TestTrue(TEXT("First punch shows POW"), HasPopup(TEXT("T_VT_Hit_Pow")));
    const float ShakeScale = .5f * VTUserSettings::GetImpactShake();
    TestEqual(TEXT("Attacker receives local jab recoil"), Attacker->RecoilDegrees, .32f * ShakeScale);
    TestEqual(TEXT("Target receives local jab recoil"), Defender->RecoilDegrees, .42f * ShakeScale);
    const FRotator ControlBefore = AttackerPC->GetControlRotation();
    FMinimalViewInfo StartView, PeakView, EndView;
    Attacker->CalcCamera(0.f, StartView);
    Attacker->RecoilStart -= .02;
    Attacker->CalcCamera(.02f, PeakView);
    Attacker->RecoilStart -= .10;
    Attacker->CalcCamera(.10f, EndView);
    TestTrue(TEXT("Camera peaks at configured strength"),
        FMath::IsNearlyEqual(PeakView.Rotation.Pitch - StartView.Rotation.Pitch, .32 * ShakeScale, .0001));
    TestTrue(TEXT("Camera returns to original rotation"), StartView.Rotation.Equals(EndView.Rotation));
    TestTrue(TEXT("Camera leaves control rotation intact"), AttackerPC->GetControlRotation().Equals(ControlBefore));
    TestTrue(TEXT("Impact starts stun"), Defender->IsHitStunned());
    TestFalse(TEXT("Impact interrupts the defender's pending attack"), Defender->PendingAttacker.IsValid());
    TestFalse(TEXT("Impact clears the defender's fallback timer"), Defender->FallbackHitTimer.IsValid());
    TestTrue(TEXT("Impact starts hit animation"), Defender->CurrentArtAnim == Defender->HitReactAnim);
    TestTrue(TEXT("Impact starts hit flash"), Defender->HitFlash->Intensity > 0.f);
    Defender->Move(MoveSideways);
    TestTrue(TEXT("Stun clears queued input and rejects new movement"), Defender->GetPendingMovementInputVector().IsNearlyZero());
    TestTrue(TEXT("Stun rejects movement acceleration from network moves"),
        DefenderMovement->ConstrainInputAcceleration(FVector(0.f, 1.f, 0.f)).IsNearlyZero());
    const FRotator HitRotation = Defender->GetActorRotation();
    DefenderMovement->bOrientRotationToMovement = false;
    DefenderMovement->bUseControllerDesiredRotation = true;
    DefenderPC->SetControlRotation(HitRotation + FRotator(0.f, 90.f, 0.f));
    DefenderMovement->PhysicsRotation(0.1f);
    TestTrue(TEXT("Stun preserves facing"), Defender->GetActorRotation().Equals(HitRotation));
    TestTrue(TEXT("Stun preserves launch velocity"), DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f)));
    Defender->StartJump();
    TestFalse(TEXT("Stun rejects jump input"), Defender->bPressedJump);
    Defender->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Stun rejects new attacks"), Defender->PendingAttacker.IsValid());
    TestNotNull(TEXT("Hit overlay active"), Defender->GetMesh()->GetOverlayMaterial());
    TestNull(TEXT("Attacker retains original material"), Attacker->GetMesh()->GetOverlayMaterial());
    Defender->FlashStart -= .1;
    Defender->UpdateHitFlash();
    TestTrue(TEXT("Flash expires independently of stun"), Defender->IsHitStunned());
    Defender->HitStunUntil = World->GetTimeSeconds();
    TestNull(TEXT("Overlay expires during hit stop"), Defender->GetMesh()->GetOverlayMaterial());
    TestEqual(TEXT("Flash turns off after impact"), Defender->HitFlash->Intensity, 0.f);
    Defender->Move(MoveSideways);
    TestFalse(TEXT("Movement is restored after stun"), Defender->GetPendingMovementInputVector().IsNearlyZero());
    TestFalse(TEXT("Acceleration is restored after stun"),
        DefenderMovement->ConstrainInputAcceleration(FVector(0.f, 1.f, 0.f)).IsNearlyZero());
    DefenderMovement->PhysicsRotation(0.1f);
    TestFalse(TEXT("Rotation is restored after stun"), Defender->GetActorRotation().Equals(HitRotation));
    TestFalse(TEXT("An attack cannot resolve twice"), Attacker->PendingAttacker.IsValid());

    Attacker->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Punch cooldown blocks repeat"), Attacker->PendingAttacker.IsValid());
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("Kick has an independent cooldown"), Attacker->PendingAttacker.IsValid());

    // Isolate the landing from the tower and the other fighter.
    AActor* Floor = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Result landing floor"), Floor)) return false;
    UBoxComponent* Surface = NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Surface);
    Surface->InitBoxExtent(FVector(300.f, 300.f, 10.f));
    Surface->SetCollisionProfileName(TEXT("BlockAll"));
    Surface->RegisterComponent();
    Surface->SetWorldLocation(FVector(-1000.f, 0.f, -10.f));

    const double CapsuleHalfHeight = Attacker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector AirborneLocation(-1000.f, 0.f, CapsuleHalfHeight + 50.f);
    UVTVendingMovementComponent* AttackerMovement = CastChecked<UVTVendingMovementComponent>(Attacker->GetCharacterMovement());
    AttackerMovement->SetMovementMode(MOVE_Falling);
    const FVector AirborneVelocity(100.f, 0.f, 75.f);
    AttackerMovement->Velocity = AirborneVelocity;
    Attacker->AddMovementInput(FVector::RightVector, 1.f, true);
    Attacker->Jump();
    Attacker->LaunchCharacter(FVector(300.f, 0.f, 100.f), true, true);

    AttackerPC->SetGameplayPhase(EVTMatchPhase::Result);
    TestTrue(TEXT("Airborne Result keeps falling physics"), AttackerMovement->IsFalling());
    TestTrue(TEXT("Airborne Result preserves current momentum"), AttackerMovement->Velocity.Equals(AirborneVelocity));
    TestFalse(TEXT("Result releases held jump"), Attacker->bPressedJump);
    TestFalse(TEXT("Result discards a queued launch"), AttackerMovement->HandlePendingLaunch());
    Attacker->Move(MoveSideways);
    TestTrue(TEXT("Result clears queued input and rejects new movement"), Attacker->GetPendingMovementInputVector().IsNearlyZero());
    TestTrue(TEXT("Result rejects movement acceleration from network moves"),
        AttackerMovement->ConstrainInputAcceleration(FVector::RightVector).IsNearlyZero());
    TestFalse(TEXT("Result clears the queued fallback"), Attacker->FallbackHitTimer.IsValid());
    TestFalse(TEXT("Result clears the pending attack"), Attacker->PendingAttacker.IsValid());
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Late kick cannot damage tower"), Upper->GetCurrentHP(), 35.f);
    TestFalse(TEXT("Late callback after Result cannot launch"), DefenderMovement->HandlePendingLaunch());
    Attacker->NextKickTime = 0.0;
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestFalse(TEXT("Airborne Result rejects new attacks"), Attacker->PendingAttacker.IsValid());

    constexpr float SimulationStep = 1.f / 60.f;
    const FVector CombatLocation = Attacker->GetActorLocation();
    const FRotator CombatRotation = Attacker->GetActorRotation();
    Attacker->SetActorLocation(AirborneLocation, false, nullptr, ETeleportType::TeleportPhysics);
    AttackerMovement->PerformMovement(SimulationStep);
    TestTrue(TEXT("The in-progress jump can finish rising"), Attacker->GetActorLocation().Z > AirborneLocation.Z);
    for (int32 Step = 0; Step < 60 && AttackerMovement->IsFalling(); ++Step)
    {
        AttackerMovement->PerformMovement(SimulationStep);
    }
    const FVector LandedLocation = Attacker->GetActorLocation();
    TestTrue(TEXT("The character reaches the floor"), FMath::IsNearlyEqual(LandedLocation.Z, CapsuleHalfHeight, 5.0));
    TestTrue(TEXT("Landing in Result disables movement"), AttackerMovement->MovementMode == MOVE_None);
    TestTrue(TEXT("Landing in Result clears velocity"), AttackerMovement->Velocity.IsNearlyZero());
    AttackerMovement->PerformMovement(SimulationStep);
    TestTrue(TEXT("The character stays in place after landing"), Attacker->GetActorLocation().Equals(LandedLocation));
    Attacker->SetActorLocationAndRotation(CombatLocation, CombatRotation, false, nullptr, ETeleportType::TeleportPhysics);

    // 가드: 에셋 로드, 이동속도 50%, 공격 차단, 넉백 25% 경감
    TestNotNull(TEXT("Guard animation A_VT_Guard loaded"), Defender->GuardAnim.Get());
    AttackerPC->SetGameplayPhase(EVTMatchPhase::Fight);
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Fight);
    Attacker->NextPunchTime = 0.0;
    Defender->AttackMoveUntil = 0.0;   // earlier swings' slow-down is not part of the guard speed check
    Defender->ServerSetGuarding(true);
    TestTrue(TEXT("Guard activates during Fight"), Defender->IsGuarding());
    TestEqual(TEXT("Guard halves walk speed"), DefenderMovement->MaxWalkSpeed, Defender->BaseWalkSpeed * Defender->GuardSpeedScale);
    Defender->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Cannot attack while guarding"), Defender->PendingAttacker.IsValid());
    Attacker->ServerAttack(EVTAttackType::Punch);
    Attacker->ResolvePendingHit();
    TestNotNull(TEXT("Guard rim active"), Defender->GetMesh()->GetOverlayMaterial());
    TestEqual(TEXT("Guard has no orange light"), Defender->HitFlash->Intensity, 0.f);
    TestTrue(TEXT("Guard shows BLOCK"), HasPopup(TEXT("T_VT_Hit_Block")));
    TestFalse(TEXT("Guard prevents hit stun"), Defender->IsHitStunned());
    TestTrue(TEXT("Guarded punch still launches with reduced knockback"), DefenderMovement->HandlePendingLaunch());
    TestTrue(TEXT("Guard scales knockback by GuardKnockbackScale"),
        DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f) * Defender->GuardKnockbackScale));
    Defender->ServerSetGuarding(false);
    TestFalse(TEXT("Guard releases cleanly"), Defender->IsGuarding());
    TestEqual(TEXT("Walk speed restored after guard"), DefenderMovement->MaxWalkSpeed, Defender->BaseWalkSpeed);

    // Result locks the defender's movement mode, so exercise it after the Fight launch checks.
    DefenderMovement->SetMovementMode(MOVE_Walking);
    Defender->ServerSetGuarding(true);
    TestTrue(TEXT("Defender is guarding before Result"), Defender->IsGuarding());
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Result);
    TestTrue(TEXT("Grounded Result disables movement immediately"), DefenderMovement->MovementMode == MOVE_None);
    TestFalse(TEXT("Result clears guarding"), Defender->IsGuarding());
    TestNull(TEXT("Result removes guard overlay"), Defender->GetMesh()->GetOverlayMaterial());

    // Low object sitting flush on a Visibility-blocking floor (Snack: 10..22.5cm above ground)
    // must be hit by a grounded Punch, while a vertical wall between attacker and target still blocks.
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Stack);
    AVTTower* LowTower = World->SpawnActor<AVTTower>(FVector(-900.f, 0.f, 0.f), FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Low ground tower"), LowTower)) return false;
    LowTower->AddItem(EVTItemKind::Snack, 0.f, 200.f);
    AVTStackItem* LowSnack = LowTower->GetTopItem();
    if (!TestNotNull(TEXT("Low snack spawned"), LowSnack)) return false;
    const float SnackInitialHP = LowSnack->GetCurrentHP();

    Defender->SetActorLocation(FVector(-500.f, 0.f, CapsuleHalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
    Attacker->SetActorLocationAndRotation(FVector(-1000.f, 0.f, CapsuleHalfHeight), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Attacker->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    AttackerPC->SetGameplayPhase(EVTMatchPhase::Fight);
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Fight);
    Attacker->NextPunchTime = 0.0;
    Attacker->ServerAttack(EVTAttackType::Punch);
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Grounded punch hits low snack on blocking floor"), LowSnack->GetCurrentHP(), SnackInitialHP - 10.f);

    AActor* Wall = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Wall occluder"), Wall)) return false;
    UBoxComponent* WallBox = NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(WallBox);
    WallBox->InitBoxExtent(FVector(5.f, 100.f, 100.f));
    WallBox->SetCollisionProfileName(TEXT("BlockAll"));
    WallBox->RegisterComponent();
    WallBox->SetWorldLocation(FVector(-935.f, 0.f, 100.f));
    Attacker->NextPunchTime = 0.0;
    Attacker->ServerAttack(EVTAttackType::Punch);
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Vertical wall still occludes punch"), LowSnack->GetCurrentHP(), SnackInitialHP - 10.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTCharacterMotionTest, "VendingTower.Combat.CharacterMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTCharacterMotionTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Motion test world"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    AVTVendingCharacter* Character = World->SpawnActor<AVTVendingCharacter>();
    if (!TestNotNull(TEXT("Motion test character"), Character)
        || !TestNotNull(TEXT("Run asset"), Character->RunAnim.Get())
        || !TestNotNull(TEXT("Aerial jump asset"), Character->JumpAirAnim.Get()))
    {
        return false;
    }

    UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
    USkeletalMeshComponent* Mesh = Character->GetMesh();
    Movement->SetMovementMode(MOVE_Walking);
    Movement->Velocity = FVector(500.f, 0.f, 0.f);
    Character->UpdateArtAnim();
    TestTrue(TEXT("Full movement speed uses the run cycle"), Character->CurrentArtAnim == Character->RunAnim);
    if (!TestNotNull(TEXT("Single-node animation instance"), Mesh->GetSingleNodeInstance())) return false;
    TestTrue(TEXT("Run animation loops"), Mesh->GetSingleNodeInstance()->IsLooping());
    Movement->Velocity = FVector(175.f, 0.f, 0.f);
    Character->UpdateArtAnim();
    TestTrue(TEXT("Low movement speed uses the walk"), Character->CurrentArtAnim == Character->WalkAnim);

    Movement->SetMovementMode(MOVE_Falling);
    Movement->Velocity.Z = Movement->JumpZVelocity;
    Character->UpdateArtAnim();
    TestTrue(TEXT("Takeoff uses aerial animation"), Character->CurrentArtAnim == Character->JumpAirAnim);
    TestFalse(TEXT("Aerial animation never loops"), Mesh->GetSingleNodeInstance()->IsLooping());
    TestTrue(TEXT("Aerial animation begins at takeoff"), FMath::IsNearlyZero(Mesh->GetPosition()));

    Movement->Velocity.Z = 0.f;
    Character->UpdateArtAnim();
    const float Apex = Mesh->GetPosition();
    TestTrue(TEXT("Apex is halfway through the same animation"),
        FMath::IsNearlyEqual(Apex, Character->JumpAirAnim->GetPlayLength() * 0.5f));
    Movement->Velocity.Z = 20.f;
    Character->UpdateArtAnim();
    TestEqual(TEXT("A correction does not rewind the jump"), Mesh->GetPosition(), Apex);

    Movement->Velocity.Z = -Movement->JumpZVelocity * 2.f;
    Character->UpdateArtAnim();
    const float FallEnd = Mesh->GetPosition();
    TestTrue(TEXT("A long fall reaches the last aerial pose"),
        FMath::IsNearlyEqual(FallEnd, Character->JumpAirAnim->GetPlayLength()));
    Character->UpdateArtAnim();
    TestEqual(TEXT("A long fall holds its pose"), Mesh->GetPosition(), FallEnd);

    Movement->SetMovementMode(MOVE_Walking);
    Character->UpdateArtAnim();
    TestTrue(TEXT("Ground contact plays the landing animation"), Character->CurrentArtAnim == Character->JumpLandAnim);
    TestFalse(TEXT("Landing does not loop"), Mesh->GetSingleNodeInstance()->IsLooping());
    return true;
}

#endif
