#include "VTVendingCharacter.h"
#include "VTAnimNotify_Hit.h"
#include "../VTPlayerController.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "UObject/ConstructorHelpers.h"

AVTVendingCharacter::AVTVendingCharacter()
{
    bReplicates = true;
    SetReplicateMovement(true);
    GetCapsuleComponent()->InitCapsuleSize(50.f, 90.f);
    bUseControllerRotationPitch = false;
    bUseControllerRotationYaw = false;
    bUseControllerRotationRoll = false;

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = true;
    Movement->RotationRate = FRotator(0.f, 500.f, 0.f);
    Movement->MaxWalkSpeed = 500.f;
    Movement->JumpZVelocity = 315.f;
    Movement->AirControl = 0.35f;

    GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
    // The server must advance hit notifies even when this mesh is off-screen.
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;

    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(RootComponent);
    CameraBoom->TargetArmLength = 400.f;
    CameraBoom->bUsePawnControlRotation = true;

    FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);

    PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
    PlaceholderMesh->SetupAttachment(RootComponent);
    PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PlaceholderMesh->SetRelativeScale3D(FVector(0.7f, 0.55f, 1.8f));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    PlaceholderMesh->SetStaticMesh(Cube.Object);

    Kick.Cooldown = 1.2f;
    Kick.Damage = 20.f;
    Kick.TraceEnd = 160.f;
    Kick.TraceRadius = 60.f;
    Kick.LaunchForward = 600.f;
    Kick.LaunchUp = 200.f;
}

void AVTVendingCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    if (!Input || !PC)
    {
        return;
    }

    if (PC->MoveAction)
    {
        Input->BindAction(PC->MoveAction, ETriggerEvent::Triggered, this, &AVTVendingCharacter::Move);
    }
    if (PC->LookAction)
    {
        Input->BindAction(PC->LookAction, ETriggerEvent::Triggered, this, &AVTVendingCharacter::Look);
    }
    if (PC->MouseLookAction && PC->MouseLookAction != PC->LookAction)
    {
        Input->BindAction(PC->MouseLookAction, ETriggerEvent::Triggered, this, &AVTVendingCharacter::Look);
    }
    if (PC->JumpAction)
    {
        Input->BindAction(PC->JumpAction, ETriggerEvent::Started, this, &AVTVendingCharacter::StartJump);
        Input->BindAction(PC->JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
        Input->BindAction(PC->JumpAction, ETriggerEvent::Canceled, this, &ACharacter::StopJumping);
    }
    if (PC->PunchAction)
    {
        Input->BindAction(PC->PunchAction, ETriggerEvent::Started, this, &AVTVendingCharacter::PunchPressed);
    }
    if (PC->KickAction)
    {
        Input->BindAction(PC->KickAction, ETriggerEvent::Started, this, &AVTVendingCharacter::KickPressed);
    }
}

void AVTVendingCharacter::Move(const FInputActionValue& Value)
{
    const AVTPlayerController* PC = GetFightController();
    if (!PC)
    {
        return;
    }

    const FVector2D Axes = Value.Get<FVector2D>();
    const FRotationMatrix CameraYaw(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f));
    AddMovementInput(CameraYaw.GetUnitAxis(EAxis::X), Axes.Y);
    AddMovementInput(CameraYaw.GetUnitAxis(EAxis::Y), Axes.X);
}

void AVTVendingCharacter::Look(const FInputActionValue& Value)
{
    if (GetFightController())
    {
        const FVector2D Axes = Value.Get<FVector2D>();
        AddControllerYawInput(Axes.X);
        AddControllerPitchInput(Axes.Y);
    }
}

void AVTVendingCharacter::StartJump()
{
    if (GetFightController())
    {
        Jump();
    }
}

void AVTVendingCharacter::PunchPressed()
{
    if (GetFightController())
    {
        ServerAttack(EVTAttackType::Punch);
    }
}

void AVTVendingCharacter::KickPressed()
{
    if (GetFightController())
    {
        ServerAttack(EVTAttackType::Kick);
    }
}

AVTPlayerController* AVTVendingCharacter::GetFightController() const
{
    AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    return IsValid(PC) && PC->GetPawn() == this && PC->GetGameplayPhase() == EVTMatchPhase::Fight ? PC : nullptr;
}

const FVTAttackSettings* AVTVendingCharacter::GetAttackSettings(EVTAttackType AttackType) const
{
    switch (AttackType)
    {
        case EVTAttackType::Punch: return &Punch;
        case EVTAttackType::Kick: return &Kick;
        default: return nullptr;
    }
}

void AVTVendingCharacter::ServerAttack_Implementation(EVTAttackType AttackType)
{
    AVTPlayerController* Attacker = GetFightController();
    const FVTAttackSettings* Attack = GetAttackSettings(AttackType);
    if (!HasAuthority() || !Attacker || !Attack || PendingAttacker.IsValid())
    {
        return;
    }

    double& NextAttackTime = AttackType == EVTAttackType::Punch ? NextPunchTime : NextKickTime;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextAttackTime)
    {
        return;
    }

    NextAttackTime = Now + Attack->Cooldown;
    PendingAttacker = Attacker;
    PendingAttack = AttackType;
    UAnimMontage* Montage = Attack->Montage.Get();
    const bool bPlayingMontage = Montage && PlayAnimMontage(Montage) > 0.f;
    if (PendingAttacker.Get() != Attacker || GetFightController() != Attacker)
    {
        CancelPendingHit();
        return;
    }

    UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
    if (bPlayingMontage && AnimInstance)
    {
        FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Montage);
        const bool bHasHitNotify = Montage->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event)
        {
            return Cast<UVTAnimNotify_Hit>(Event.Notify.Get()) != nullptr;
        });
        if (MontageInstance && bHasHitNotify)
        {
            PendingMontageInstanceId = MontageInstance->GetInstanceID();
            FOnMontageEnded OnEnded;
            OnEnded.BindUObject(this, &AVTVendingCharacter::HandleAttackMontageEnded, PendingMontageInstanceId);
            AnimInstance->Montage_SetEndDelegate(OnEnded, Montage);
        }
    }

    if (PendingMontageInstanceId == INDEX_NONE)
    {
        GetWorldTimerManager().SetTimer(FallbackHitTimer, this, &AVTVendingCharacter::ResolvePendingHit,
            FMath::Max(0.01f, FallbackHitDelay), false);
    }
    MulticastPlayAttack(AttackType);
}

void AVTVendingCharacter::MulticastPlayAttack_Implementation(EVTAttackType AttackType)
{
    if (!HasAuthority())
    {
        if (const FVTAttackSettings* Attack = GetAttackSettings(AttackType))
        {
            if (Attack->Montage)
            {
                PlayAnimMontage(Attack->Montage);
            }
        }
    }
}

void AVTVendingCharacter::HandleAttackNotify(const USkeletalMeshComponent* Mesh, int32 MontageInstanceId)
{
    if (HasAuthority() && Mesh == GetMesh() && PendingMontageInstanceId != INDEX_NONE
        && PendingMontageInstanceId == MontageInstanceId)
    {
        ResolvePendingHit();
    }
}

void AVTVendingCharacter::HandleAttackMontageEnded(UAnimMontage*, bool, int32 MontageInstanceId)
{
    if (PendingMontageInstanceId == MontageInstanceId)
    {
        CancelPendingHit();
    }
}

void AVTVendingCharacter::CancelPendingHit()
{
    GetWorldTimerManager().ClearTimer(FallbackHitTimer);
    PendingAttacker.Reset();
    PendingMontageInstanceId = INDEX_NONE;
}

void AVTVendingCharacter::ResolvePendingHit()
{
    AVTPlayerController* Attacker = PendingAttacker.Get();
    const FVTAttackSettings* Attack = GetAttackSettings(PendingAttack);
    CancelPendingHit();
    if (HasAuthority() && Attacker && Attacker == GetFightController() && Attack)
    {
        DoHitTrace(*Attack, Attacker);
    }
}

void AVTVendingCharacter::DoHitTrace(const FVTAttackSettings& Attack, AVTPlayerController* Attacker)
{
    const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
    const FVector Origin = GetActorLocation();
    const FVector Start = Origin + Forward * AttackTraceStart;
    const FVector End = Origin + Forward * FMath::Max(AttackTraceStart, Attack.TraceEnd);
    const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VTCombat), false, this);
    const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::AllObjects);
    TArray<FHitResult> Hits;
    GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects,
        FCollisionShape::MakeSphere(Attack.TraceRadius), QueryParams);

    // An object sweep enumerates targets even when they physically block one another.
    // Keep level geometry that blocks Visibility as the cutoff for the swing.
    float OcclusionTime = TNumericLimits<float>::Max();
    for (const FHitResult& Hit : Hits)
    {
        const AActor* Actor = Hit.GetActor();
        const UPrimitiveComponent* Component = Hit.GetComponent();
        if (Actor && Component && !Actor->IsA<AVTVendingCharacter>()
            && !Actor->IsA<AVTStackItem>() && !Actor->IsA<AVTTower>()
            && Component->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block)
        {
            OcclusionTime = FMath::Min(OcclusionTime, Hit.Time);
        }
    }

    TSet<AActor*> AffectedActors;
    for (const FHitResult& Hit : Hits)
    {
        if (GetFightController() != Attacker)
        {
            break;
        }
        if (Hit.Time >= OcclusionTime)
        {
            continue;
        }

        if (const AVTStackItem* Item = Cast<AVTStackItem>(Hit.GetActor()))
        {
            AVTTower* Tower = Cast<AVTTower>(Item->GetOwner());
            const AVTPlayerController* TowerOwner = IsValid(Tower) ? Cast<AVTPlayerController>(Tower->GetOwner()) : nullptr;
            if (IsValid(TowerOwner) && TowerOwner != Attacker && !AffectedActors.Contains(Tower))
            {
                AffectedActors.Add(Tower);
                Tower->ApplyDamageToTop(Attack.Damage, Attacker);
            }
        }
        else if (AVTVendingCharacter* Opponent = Cast<AVTVendingCharacter>(Hit.GetActor()))
        {
            AVTPlayerController* OpponentController = Opponent->GetFightController();
            if (OpponentController && OpponentController != Attacker && !AffectedActors.Contains(Opponent))
            {
                AffectedActors.Add(Opponent);
                Opponent->LaunchCharacter(Forward * Attack.LaunchForward + FVector::UpVector * Attack.LaunchUp,
                    true, true);
            }
        }
    }
}

void AVTVendingCharacter::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
    if (HasAuthority() && PendingAttacker.IsValid() && !GetFightController())
    {
        CancelPendingHit();
    }
}

void AVTVendingCharacter::UnPossessed()
{
    CancelPendingHit();
    Super::UnPossessed();
}

void AVTVendingCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelPendingHit();
    Super::EndPlay(EndPlayReason);
}
