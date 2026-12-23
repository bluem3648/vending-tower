// AVTVendingCharacter: HP / knock-down / death / respawn, and the skills
// (LeftShift dash, E item throw, Q grappling hook). Combat basics are in VTVendingCharacter.cpp.

#include "VTVendingCharacter.h"

#include "VTHitPopup.h"
#include "VTSkillActors.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VTAudio.h"
#include "../VendingTower.h"
#include "../AI/VTBotController.h"
#include "../VTGameMode.h"
#include "../VTPlayerController.h"
#include "../VTHUD.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

namespace
{
    enum : uint8 { SkillDash = 0, SkillThrow = 1, SkillHook = 2 };
    constexpr float HookFlySpeed = 5200.f;
    constexpr float HookReach = 2600.f;
    constexpr float ThrowSpeed = 2700.f;
    const FLinearColor DashColor(1.f, 0.16f, 0.05f);   // red streak energy
    const FLinearColor DashHot(1.f, 0.5f, 0.1f);       // orange core
    // afterimages cycle red, orange, yellow, green, blue, indigo, violet
    const FLinearColor RainbowColors[] = { FLinearColor(1.f, 0.05f, 0.05f), FLinearColor(1.f, 0.35f, 0.f), FLinearColor(1.f, 0.85f, 0.f),
        FLinearColor(0.1f, 1.f, 0.15f), FLinearColor(0.05f, 0.35f, 1.f), FLinearColor(0.2f, 0.05f, 0.9f), FLinearColor(0.7f, 0.1f, 1.f) };
    // where the trail streaks come off the body (local: X forward, Y right, Z up from the capsule centre)
    const FVector StreakOffsets[] = { FVector(-10, -38, 45), FVector(-10, 38, 20), FVector(-20, 0, 85), FVector(-5, -25, -50), FVector(-5, 25, -55) };
    const FName HandSocket(TEXT("socket_hand_r"));
}

bool AVTVendingCharacter::IsKnockedDown() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() < KnockDownUntil;
}

float AVTVendingCharacter::GetRespawnLeft() const
{
    return bDead && GetWorld() ? FMath::Max(0.f, RespawnDelay - static_cast<float>(GetWorld()->GetTimeSeconds() - DiedAt)) : 0.f;
}

float AVTVendingCharacter::GetSkillCooldownLeft(int32 Skill) const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    const double Next = Skill == SkillDash ? NextDashTime : (Skill == SkillThrow ? NextThrowTime : NextHookTime);
    return FMath::Max(0.f, static_cast<float>(Next - Now));
}

// ---------------------------------------------------------------- HP

void AVTVendingCharacter::ApplyFighterDamage(float Amount, AVTVendingCharacter* Source, bool bKnockDown, const FVector& Push)
{
    if (!HasAuthority() || bDead || !FMath::IsFinite(Amount) || Amount <= 0.f) return;
    EmoteIndex = 0;   // getting hit ends the emote

    Health = FMath::Max(0.f, Health - Amount);
    ForceNetUpdate();
    UE_LOG(LogVendingTower, Verbose, TEXT("[Fight] %s -> %s: %.0f (남은 HP %.0f)"),
        *GetNameSafe(Source ? Source->GetController() : nullptr), *GetNameSafe(GetController()), Amount, Health);
    // the attacker's own camera shakes a little: the hit landed (skills hit harder)
    if (IsValid(Source) && Source != this)
    {
        Source->ClientHitConfirm(FMath::Clamp(Amount / 20.f, .45f, 1.f) * (bKnockDown ? 1.2f : 1.f));
    }
    if (bPracticeDummy)
    {
        // practice target: never dies and stays where it is; skills still knock it down
        if (Health <= 0.f) Health = MaxHealth;
        if (bKnockDown && !IsKnockedDown())
        {
            CancelPendingHit();
            MulticastKnockDown(Push.GetSafeNormal2D());
        }
        return;
    }
    if (Health <= 0.f)
    {
        // HP out: fall down, stay down, come back at the centre
        bDead = true;
        CancelPendingHit();
        SetGuardingInternal(false);
        GetWorldTimerManager().ClearTimer(ThrowTimer);
        if (!Push.IsNearlyZero()) LaunchCharacter(Push, true, true);
        MulticastDie(bKnockDown);
        GetWorldTimerManager().SetTimer(RespawnTimer, this, &AVTVendingCharacter::Respawn, RespawnDelay, false);
        return;
    }
    if (bKnockDown && !IsKnockedDown())
    {
        // skill hit: thrown onto the back, then gets up
        CancelPendingHit();
        SetGuardingInternal(false);
        GetWorldTimerManager().ClearTimer(ThrowTimer);
        LaunchCharacter(Push, true, true);
        MulticastKnockDown(Push.GetSafeNormal2D());
    }
}

void AVTVendingCharacter::MulticastKnockDown_Implementation(FVector_NetQuantizeNormal PushDir)
{
    const double Now = GetWorld()->GetTimeSeconds();
    CancelSkills();
    if (!FVector(PushDir).IsNearlyZero())
    {
        SetActorRotation(FRotator(0.f, (-FVector(PushDir)).Rotation().Yaw, 0.f));   // face the hit: fall backwards
    }
    const float Length = KnockDownAnim ? KnockDownAnim->GetPlayLength() / KnockDownRate : 1.5f;
    KnockDownUntil = HitStunUntil = OneShotUntil = Now + Length;
    AttackMoveUntil = AttackLockUntil = 0.0;
    ConsumeMovementInputVector();
    if (KnockDownAnim)
    {
        CurrentArtAnim = nullptr;
        PlayArtAnim(KnockDownAnim, false, KnockDownRate);
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        VTAudio::PlayAt(this, TEXT("SFX_VT_Hit_Character"), GetActorLocation(), 1.f, 0.82f);
        AVTHitPopup::Spawn(this, GetActorLocation() + FVector(0.f, 0.f, 30.f), EVTHitWord::Kaboom);
    }
}

void AVTVendingCharacter::MulticastDie_Implementation(bool bPopup)
{
    const double Now = GetWorld()->GetTimeSeconds();
    CancelSkills();
    bDead = true;
    DiedAt = Now;
    HitStunUntil = OneShotUntil = Now + 1.0e6;
    KnockDownUntil = 0.0;
    AttackMoveUntil = AttackLockUntil = 0.0;
    ConsumeMovementInputVector();
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);   // others walk over the body
    if (DieAnim)
    {
        CurrentArtAnim = nullptr;
        PlayArtAnim(DieAnim, false, 1.3f);   // ends lying down and stays there
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        VTAudio::PlayAt(this, TEXT("SFX_VT_Hit_Character"), GetActorLocation(), 1.f, 0.7f);
        if (bPopup) AVTHitPopup::Spawn(this, GetActorLocation() + FVector(0.f, 0.f, 30.f), EVTHitWord::Kaboom);
    }
}

void AVTVendingCharacter::Respawn()
{
    if (!HasAuthority()) return;
    AController* PC = GetController();
    if (!VTMatch::IsPlayer(PC) || VTMatch::GetPhase(PC) != EVTMatchPhase::Fight) return;   // the match ended: stay down

    FRotator Rotation = GetActorRotation();
    FVector Location = GetActorLocation();
    if (AVTGameMode* GM = GetWorld()->GetAuthGameMode<AVTGameMode>())
    {
        Location = GM->FindArenaSpawn(FMath::FRandRange(0.f, 360.f), Rotation);
    }
    Health = MaxHealth;
    bDead = false;
    ForceNetUpdate();
    TeleportTo(Location, Rotation, false, true);
    MulticastRespawn(Location, Rotation.Yaw);
    if (APlayerController* Human = Cast<APlayerController>(PC)) Human->ClientSetRotation(Rotation, true);
    else PC->SetControlRotation(Rotation);
}

void AVTVendingCharacter::MulticastRespawn_Implementation(FVector_NetQuantize Location, float Yaw)
{
    bDead = false;
    HitStunUntil = OneShotUntil = KnockDownUntil = 0.0;
    EmoteIndex = 0;
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    GetCharacterMovement()->StopMovementImmediately();
    if (!HasAuthority())
    {
        SetActorLocationAndRotation(Location, FRotator(0.f, Yaw, 0.f));
    }
    CurrentArtAnim = nullptr;
}

// ---------------------------------------------------------------- skills: input and aim

bool AVTVendingCharacter::CanUseSkill() const
{
    return GetFightController() && !bDead && !IsHitStunned() && !IsAttackLocked() && !bDashing && !bHookPulling && !bIsGuarding;
}

void AVTVendingCharacter::DashPressed() { TrySkill(SkillDash); }
void AVTVendingCharacter::ThrowPressed() { TrySkill(SkillThrow); }
void AVTVendingCharacter::HookPressed() { TrySkill(SkillHook); }

void AVTVendingCharacter::TrySkill(uint8 Skill)
{
    if (!CanUseSkill() || GetSkillCooldownLeft(Skill) > 0.f || (Skill == SkillThrow && IsExplorer())) return;
    StopEmote();
    const FVector Aim = GetAimPoint();
    if (Skill != SkillDash) FaceAim(Aim);   // turn to the crosshair right away on this machine
    ServerSkill(Skill, Aim);
}

FVector AVTVendingCharacter::GetAimPoint() const
{
    if (const AVTBotController* Bot = Cast<AVTBotController>(GetController())) return Bot->GetAimPoint();
    // what the screen-centre crosshair is on
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || !PC->PlayerCameraManager)
    {
        return GetActorLocation() + GetActorForwardVector() * 1000.f;
    }
    // through the crosshair, which sits a bit above the screen centre
    FVector Start = PC->PlayerCameraManager->GetCameraLocation();
    FVector Dir = PC->PlayerCameraManager->GetCameraRotation().Vector();
    int32 SizeX = 0, SizeY = 0;
    PC->GetViewportSize(SizeX, SizeY);
    if (SizeX > 0 && SizeY > 0)
    {
        PC->DeprojectScreenPositionToWorld(SizeX * 0.5f, SizeY * AVTHUD::CrosshairHeight, Start, Dir);
    }
    const FVector End = Start + Dir * 8000.f;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTAim), false, this);
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query) ? Hit.ImpactPoint : End;
}

void AVTVendingCharacter::FaceAim(const FVector& AimPoint)
{
    const FVector To = (AimPoint - GetActorLocation()).GetSafeNormal2D();
    if (!To.IsNearlyZero())
    {
        SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
    }
}

void AVTVendingCharacter::ServerSkill_Implementation(uint8 Skill, FVector_NetQuantize AimPoint)
{
    if (Skill > SkillHook || !CanUseSkill() || GetSkillCooldownLeft(Skill) > 0.f || FVector(AimPoint).ContainsNaN()
        || (Skill == SkillThrow && IsExplorer())) return;
    EmoteIndex = 0;
    MulticastSkill(Skill, AimPoint);
}

void AVTVendingCharacter::MulticastSkill_Implementation(uint8 Skill, FVector_NetQuantize AimPoint)
{
    const double Now = GetWorld()->GetTimeSeconds();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bClient = ShowsEffectsHere();

    if (Skill == SkillDash)
    {
        NextDashTime = Now + DashCooldown;
        bDashing = true;
        DashUntil = Now + DashDuration;
        DashDir = GetActorForwardVector().GetSafeNormal2D();
        if (const AController* C = GetController())
        {
            DashDir = FRotator(0.f, C->GetControlRotation().Yaw, 0.f).Vector();   // where the camera looks
        }
        SetActorRotation(FRotator(0.f, DashDir.Rotation().Yaw, 0.f));
        UpdateGuardMovement();
        Movement->Velocity.X = DashDir.X * DashSpeed;
        Movement->Velocity.Y = DashDir.Y * DashSpeed;
        NextAfterimageTime = Now;
        StreakPoints.Reset();
        AfterimageIndex = 0;
        if (bClient)
        {
            DashAura->SetHiddenInGame(false);
            VTAudio::PlayAt(this, TEXT("SFX_VT_Swing_SpinKick"), GetActorLocation(), 0.9f, 0.62f);
        }
    }
    else if (Skill == SkillThrow)
    {
        NextThrowTime = Now + ThrowCooldown;
        FaceAim(AimPoint);
        const float Release = ThrowRelease / ThrowRate;
        if (ThrowAnim)
        {
            CurrentArtAnim = nullptr;
            PlayArtAnim(ThrowAnim, false, ThrowRate);
            OneShotUntil = Now + ThrowAnim->GetPlayLength() / ThrowRate;
        }
        AttackLockUntil = Now + Release + 0.1f;   // feet planted until the item leaves the hand (turning is free)
        AttackMoveUntil = FMath::Max(OneShotUntil, AttackLockUntil);
        ThrowReleaseAt = Now + Release;
        if (HasAuthority())
        {
            // the owner sends the final aim at release; this is only the fallback if that never comes
            PendingThrowAim = AimPoint;
            bThrowPending = true;
            GetWorldTimerManager().SetTimer(ThrowTimer, this, &AVTVendingCharacter::SpawnThrownItem, Release + 0.5f, false);
        }
    }
    else
    {
        NextHookTime = Now + HookCooldown;
        FaceAim(AimPoint);
        // right jab: the right hand fires the hook
        if (UAnimSequence* Shot = ComboAnims.IsValidIndex(1) ? ComboAnims[1].Get() : nullptr)
        {
            CurrentArtAnim = nullptr;
            PlayArtAnim(Shot, false, 1.5f, ComboHitTimes.IsValidIndex(1) ? ComboHitTimes[1] * 0.5f : 0.f);
            OneShotUntil = Now + 0.35;
        }
        AttackLockUntil = Now + 0.2;
        if (bClient)
        {
            VTAudio::PlayAt(this, TEXT("SFX_VT_Swing_Punch"), GetActorLocation(), 0.85f, 0.75f);
        }
        if (HasAuthority())
        {
            const FVector Start = GetMesh()->GetSocketLocation(HandSocket) + GetActorForwardVector() * 20.f;
            const FVector Dir = (FVector(AimPoint) - Start).GetSafeNormal();
            FActorSpawnParameters Params;
            Params.Owner = this;
            Params.Instigator = this;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if (IsValid(HookActor)) HookActor->Destroy();
            AVTGrappleHook* Hook = GetWorld()->SpawnActor<AVTGrappleHook>(Start, Dir.Rotation(), Params);
            if (Hook)
            {
                Hook->Launch(Dir * HookFlySpeed, HookReach / HookFlySpeed);
                HookActor = Hook;
            }
        }
    }
}

void AVTVendingCharacter::SpawnThrownItem()
{
    if (!HasAuthority() || !bThrowPending || bDead || IsKnockedDown()) return;
    bThrowPending = false;
    GetWorldTimerManager().ClearTimer(ThrowTimer);
    // pulled out of the vending machine and thrown from the right hand
    const FVector Start = GetMesh()->GetSocketLocation(HandSocket) + GetActorForwardVector() * 35.f;
    const FVector Dir = (PendingThrowAim - Start).GetSafeNormal();
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.Instigator = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (AVTThrownItem* Item = GetWorld()->SpawnActor<AVTThrownItem>(Start, Dir.Rotation(), Params))
    {
        // aim exactly at the crosshair: lift the shot by the drop the slight gravity adds over its flight
        const FVector Delta = PendingThrowAim - Start;
        const float Flight = FMath::Max(0.05f, Delta.Size() / ThrowSpeed);
        const float Gravity = -GetWorld()->GetGravityZ() * 0.15f;   // AVTThrownItem's gravity scale
        Item->Launch(Delta / Flight + FVector(0.f, 0.f, 0.5f * Gravity * Flight), ThrowDamage);
    }
}

// ---------------------------------------------------------------- skills: per frame

void AVTVendingCharacter::UpdateSkills(float DeltaSeconds)
{
    const double Now = GetWorld()->GetTimeSeconds();
    UCharacterMovementComponent* Movement = GetCharacterMovement();

    if (bDashing)
    {
        // can't stop, but steers toward where the camera looks
        if (const AController* C = GetController())
        {
            const FVector Want = FRotator(0.f, C->GetControlRotation().Yaw, 0.f).Vector();
            const float Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(DashDir, Want), -1.f, 1.f));
            const float MaxTurn = FMath::DegreesToRadians(DashTurnRate) * DeltaSeconds;
            if (Angle > KINDA_SMALL_NUMBER)
            {
                const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(DashDir, Want), FMath::Min(1.f, MaxTurn / Angle));
                DashDir = Turn.RotateVector(DashDir).GetSafeNormal2D();
            }
        }
        if (GetLocalRole() != ROLE_SimulatedProxy)
        {
            Movement->Velocity.X = DashDir.X * DashSpeed;
            Movement->Velocity.Y = DashDir.Y * DashSpeed;
        }
        SetActorRotation(FRotator(0.f, DashDir.Rotation().Yaw, 0.f));

        if (ShowsEffectsHere())
        {
            if (!AuraMaterial && DashAura->GetMaterial(0))
            {
                AuraMaterial = DashAura->CreateDynamicMaterialInstance(0);
                if (AuraMaterial) AuraMaterial->SetVectorParameterValue(TEXT("Color"), DashColor);
            }
            if (AuraMaterial) AuraMaterial->SetScalarParameterValue(TEXT("Fade"), 0.65f + 0.35f * FMath::Sin(Now * 70.0));
            if (Now >= NextAfterimageTime)
            {
                NextAfterimageTime = Now + 0.06;   // spaced so each colour reads on its own
                AVTAfterimage::Spawn(GetMesh(), RainbowColors[AfterimageIndex++ % UE_ARRAY_COUNT(RainbowColors)]);
            }
            // speed trail: red lightning streaks flowing back off the body, a little zig-zag
            const FTransform Body = GetActorTransform();
            const int32 Count = UE_ARRAY_COUNT(StreakOffsets);
            if (StreakPoints.Num() != Count)
            {
                StreakPoints.SetNum(Count);
                for (int32 i = 0; i < Count; ++i) StreakPoints[i] = Body.TransformPosition(StreakOffsets[i]);
            }
            for (int32 i = 0; i < Count; ++i)
            {
                const FVector Jitter(0.f, FMath::FRandRange(-9.f, 9.f), FMath::FRandRange(-9.f, 9.f));
                const FVector Point = Body.TransformPosition(StreakOffsets[i] + Jitter);
                const FVector Mid = (StreakPoints[i] + Point) * 0.5f + Body.TransformVector(FVector(0.f, FMath::FRandRange(-14.f, 14.f), FMath::FRandRange(-14.f, 14.f)));
                const FLinearColor& Color = (i % 2) ? DashHot : DashColor;
                const float Width = i == 2 ? 11.f : 7.f;
                AVTSpeedStreak::Spawn(GetWorld(), StreakPoints[i], Mid, Color, Width);
                AVTSpeedStreak::Spawn(GetWorld(), Mid, Point, Color, Width);
                StreakPoints[i] = Point;
            }
        }

        if (HasAuthority() && !IsExplorer())
        {
            TArray<FOverlapResult> Overlaps;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTDash), false, this);
            FCollisionObjectQueryParams Targets(ECC_Pawn);
            Targets.AddObjectTypesToQuery(ECC_WorldStatic);    // stacked items
            Targets.AddObjectTypesToQuery(ECC_WorldDynamic);
            GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation() + DashDir * 40.f, FQuat::Identity,
                Targets, FCollisionShape::MakeSphere(85.f), Query);
            for (const FOverlapResult& Overlap : Overlaps)
            {
                AVTVendingCharacter* Other = Cast<AVTVendingCharacter>(Overlap.GetActor());
                if (!Other || Other == this || Other->bDead || Other->IsKnockedDown() || Other->IsExplorer()) continue;
                if (Other->bIsGuarding)
                {
                    if (!Other->bPracticeDummy) Other->LaunchCharacter(DashDir * 500.f, true, false);
                    Other->MulticastGuardBlock(Other->GetActorLocation() - DashDir * 45.f + FVector::UpVector * 25.f, this);
                    Other->MulticastHitStop(GuardHitStopDuration);
                }
                else
                {
                    Other->ApplyFighterDamage(DashDamage, this, true, DashDir * 900.f + FVector::UpVector * 350.f);
                    Other->MulticastHitStop(HeavyHitStopDuration);
                    MulticastHitStop(HeavyHitStopDuration);
                }
                MulticastEndDash();
                break;
            }
            // ran into a tower: its top item takes the hit
            for (const FOverlapResult& Overlap : Overlaps)
            {
                const AVTStackItem* Item = bDashing ? Cast<AVTStackItem>(Overlap.GetActor()) : nullptr;
                AVTTower* Tower = Item ? Cast<AVTTower>(Item->GetOwner()) : nullptr;
                if (!Tower) continue;
                FHitResult Wall;
                const FVector ItemCenter = Item->GetComponentsBoundingBox().GetCenter();
                if (GetWorld()->LineTraceSingleByChannel(Wall, GetActorLocation(), ItemCenter, ECC_Visibility, Query)
                    && Wall.GetActor() != Tower && (!Wall.GetActor() || Wall.GetActor()->GetOwner() != Tower))
                {
                    continue;   // behind a wall
                }
                if (HitTowerWithSkill(Tower, DashDamage))
                {
                    MulticastHitStop(HeavyHitStopDuration);
                    MulticastEndDash();
                    break;
                }
            }
        }
        if (bDashing && Now >= DashUntil)
        {
            EndDash();
        }
    }

    // throw wind-up: the body keeps following the crosshair until the item leaves the hand
    if (ThrowReleaseAt > 0.0 && IsLocallyControlled())
    {
        const FVector Aim = GetAimPoint();
        FaceAim(Aim);
        if (Now >= ThrowReleaseAt)
        {
            ThrowReleaseAt = 0.0;
            ServerReleaseThrow(Aim);
        }
    }
    else if (Now >= ThrowReleaseAt)
    {
        ThrowReleaseAt = 0.0;
    }

    if (bHookPulling)
    {
        const AActor* Target = HookTarget.Get();
        if (HookTarget.IsStale() || (Target && Cast<AVTVendingCharacter>(Target) && Cast<AVTVendingCharacter>(Target)->IsDead()))
        {
            Target = nullptr;
        }
        const FVector Goal = Target ? Target->GetActorLocation() : HookPoint;
        const FVector To = Goal - GetActorLocation();
        const float Arrive = Target ? 150.f : 110.f;
        if (To.Size() < Arrive || Now >= HookUntil)
        {
            EndHook();
            if (HasAuthority()) MulticastHookState(false, FVector::ZeroVector, nullptr);
        }
        else
        {
            Movement->Velocity = To.GetSafeNormal() * HookPullSpeed;
            SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
        }
    }
}

bool AVTVendingCharacter::HitTowerWithSkill(AVTTower* Tower, float Damage)
{
    AController* Attacker = GetFightController();
    if (!HasAuthority() || !Attacker || IsExplorer() || !IsValid(Tower) || Tower->GetOwner() == Attacker || !Tower->GetTopItem()) return false;
    Tower->ApplyDamageToTop(Damage, Attacker, true);
    VTMatch::MarkTowerHit(Attacker, Tower);
    ClientHitConfirm(0.85f);
    return true;
}

void AVTVendingCharacter::EndDash()
{
    if (!bDashing) return;
    bDashing = false;
    UpdateGuardMovement();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->Velocity.X *= 0.3f;
    Movement->Velocity.Y *= 0.3f;
    DashAura->SetHiddenInGame(true);
}

void AVTVendingCharacter::MulticastEndDash_Implementation()
{
    EndDash();
}

void AVTVendingCharacter::EndHook()
{
    if (bHookPulling)
    {
        bHookPulling = false;
        HookTarget.Reset();
        UCharacterMovementComponent* Movement = GetCharacterMovement();
        Movement->SetMovementMode(MOVE_Falling);
        Movement->Velocity *= 0.35f;
    }
    if (HasAuthority() && IsValid(HookActor))
    {
        HookActor->Destroy();
    }
    HookActor = nullptr;
}

void AVTVendingCharacter::CancelSkills()
{
    EndDash();
    EndHook();
    ThrowReleaseAt = 0.0;
    if (HasAuthority())
    {
        bThrowPending = false;
        GetWorldTimerManager().ClearTimer(ThrowTimer);
    }
}

void AVTVendingCharacter::ServerReleaseThrow_Implementation(FVector_NetQuantize AimPoint)
{
    if (!bThrowPending || FVector(AimPoint).ContainsNaN()) return;
    PendingThrowAim = AimPoint;
    FaceAim(AimPoint);
    SpawnThrownItem();
}

void AVTVendingCharacter::OnHookHit(const FVector& Point, AActor* Target)
{
    if (!HasAuthority()) return;
    if (bDead || IsKnockedDown() || IsHitStunned())
    {
        EndHook();
        return;
    }
    MulticastHookState(true, Point, Target);
}

void AVTVendingCharacter::OnHookMissed()
{
    HookActor = nullptr;
    // a miss costs nothing: Q is ready again right away
    NextHookTime = 0.0;
    ClientResetHookCooldown();
}

void AVTVendingCharacter::ClientResetHookCooldown_Implementation()
{
    NextHookTime = 0.0;
}

void AVTVendingCharacter::ServerCancelHook_Implementation()
{
    MulticastHookState(false, FVector::ZeroVector, nullptr);
}

void AVTVendingCharacter::MulticastHookState_Implementation(bool bPull, FVector_NetQuantize Point, AActor* Target)
{
    if (!bPull)
    {
        EndHook();
        return;
    }
    bHookPulling = true;
    HookPoint = Point;
    HookTarget = Target;
    const float Distance = FVector::Dist(GetActorLocation(), Target ? Target->GetActorLocation() : FVector(Point));
    HookUntil = GetWorld()->GetTimeSeconds() + Distance / HookPullSpeed + 0.35;
    AttackLockUntil = AttackMoveUntil = 0.0;
    GetCharacterMovement()->SetMovementMode(MOVE_Flying);   // straight line, no gravity, no ground friction
    CurrentArtAnim = nullptr;
}
