#if WITH_DEV_AUTOMATION_TESTS

#include "VTVendingCharacter.h"
#include "../VTPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTCombatFallbackTest, "VendingTower.Combat.FallbackAndResult",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTCombatFallbackTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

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

    AttackerPC->SetGameplayPhase(EVTPhase::Fight);
    DefenderPC->SetGameplayPhase(EVTPhase::Fight);
    Attacker->ServerAttack(EVTAttackType::Punch);
    TestTrue(TEXT("Missing montage schedules timer"), World->GetTimerManager().TimerExists(Attacker->FallbackHitTimer));
    TestTrue(TEXT("Fallback delay is 0.2 seconds"),
        FMath::IsNearlyEqual(World->GetTimerManager().GetTimerRate(Attacker->FallbackHitTimer), 0.2f));
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("A second attack cannot replace the pending hit"), Attacker->PendingAttack == EVTAttackType::Punch);

    // Invoke the timer callback explicitly so this synchronous test does not depend on frame ticks.
    UCharacterMovementComponent* DefenderMovement = Defender->GetCharacterMovement();
    Attacker->ResolvePendingHit();
    TestTrue(TEXT("Punch launches the opponent"), DefenderMovement->HandlePendingLaunch());
    TestTrue(TEXT("Punch launch uses 300 forward and 100 up"),
        DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f)));
    TestFalse(TEXT("An attack cannot resolve twice"), Attacker->PendingAttacker.IsValid());

    Attacker->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Punch cooldown blocks repeat"), Attacker->PendingAttacker.IsValid());
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("Kick has an independent cooldown"), Attacker->PendingAttacker.IsValid());
    AttackerPC->SetGameplayPhase(EVTPhase::Result);
    TestTrue(TEXT("Result disables movement"), Attacker->GetCharacterMovement()->MovementMode == MOVE_None);
    TestFalse(TEXT("Result clears the queued fallback"), Attacker->FallbackHitTimer.IsValid());
    Attacker->ResolvePendingHit();
    TestFalse(TEXT("Late callback after Result cannot launch"), DefenderMovement->HandlePendingLaunch());
    return true;
}

#endif
