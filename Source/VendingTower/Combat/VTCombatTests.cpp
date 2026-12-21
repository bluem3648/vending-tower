#if WITH_DEV_AUTOMATION_TESTS

#include "VTVendingCharacter.h"
#include "../VTPlayerController.h"
#include "../Items/VTTower.h"
#include "../Items/VTStackItem.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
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
    UCharacterMovementComponent* DefenderMovement = Defender->GetCharacterMovement();
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Multi-hit sweep damages top once"), Upper->GetCurrentHP(), 35.f);
    TestEqual(TEXT("Bottom can is untouched"), Lower->GetCurrentHP(), 45.f);
    TestTrue(TEXT("Punch launches the opponent"), DefenderMovement->HandlePendingLaunch());
    TestTrue(TEXT("Punch launch uses 300 forward and 100 up"),
        DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f)));
    TestFalse(TEXT("An attack cannot resolve twice"), Attacker->PendingAttacker.IsValid());

    Attacker->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Punch cooldown blocks repeat"), Attacker->PendingAttacker.IsValid());
    Attacker->ServerAttack(EVTAttackType::Kick);
    TestTrue(TEXT("Kick has an independent cooldown"), Attacker->PendingAttacker.IsValid());
    AttackerPC->SetGameplayPhase(EVTMatchPhase::Result);
    TestTrue(TEXT("Result disables movement"), Attacker->GetCharacterMovement()->MovementMode == MOVE_None);
    TestFalse(TEXT("Result clears the queued fallback"), Attacker->FallbackHitTimer.IsValid());
    Attacker->ResolvePendingHit();
    TestEqual(TEXT("Late kick cannot damage tower"), Upper->GetCurrentHP(), 35.f);
    TestFalse(TEXT("Late callback after Result cannot launch"), DefenderMovement->HandlePendingLaunch());

    // 가드: 에셋 로드, 이동속도 50%, 공격 차단, 넉백 25% 경감, 결과 단계에서 해제
    TestNotNull(TEXT("Guard animation A_VT_Guard loaded"), Defender->GuardAnim.Get());
    AttackerPC->SetGameplayPhase(EVTMatchPhase::Fight);
    DefenderPC->SetGameplayPhase(EVTMatchPhase::Fight);
    Attacker->NextPunchTime = 0.0;
    Defender->ServerSetGuarding(true);
    TestTrue(TEXT("Guard activates during Fight"), Defender->IsGuarding());
    TestEqual(TEXT("Guard halves walk speed"), DefenderMovement->MaxWalkSpeed, Defender->BaseWalkSpeed * Defender->GuardSpeedScale);
    Defender->ServerAttack(EVTAttackType::Punch);
    TestFalse(TEXT("Cannot attack while guarding"), Defender->PendingAttacker.IsValid());
    Attacker->ServerAttack(EVTAttackType::Punch);
    Attacker->ResolvePendingHit();
    TestTrue(TEXT("Guarded punch still launches with reduced knockback"), DefenderMovement->HandlePendingLaunch());
    TestTrue(TEXT("Guard scales knockback by GuardKnockbackScale"),
        DefenderMovement->Velocity.Equals(FVector(300.f, 0.f, 100.f) * Defender->GuardKnockbackScale));
    Defender->ServerSetGuarding(false);
    TestFalse(TEXT("Guard releases cleanly"), Defender->IsGuarding());
    TestEqual(TEXT("Walk speed restored after guard"), DefenderMovement->MaxWalkSpeed, Defender->BaseWalkSpeed);
    return true;
}

#endif
