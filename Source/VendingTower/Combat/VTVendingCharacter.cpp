#include "VTVendingCharacter.h"
#include "VTAnimNotify_Hit.h"
#include "../VTPauseMenuWidget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../VTAudio.h"
#include "../AI/VTBotController.h"
#include "../VTPlayerController.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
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
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../VTGameState.h"

namespace
{
constexpr float HitStunDuration = 0.35f;
constexpr float HitFlashIntensity = 1250.f;
}

AVTVendingCharacter::AVTVendingCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UVTVendingMovementComponent>(ACharacter::CharacterMovementComponentName))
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
    Movement->MaxWalkSpeed = 680.f;
    BaseWalkSpeed = Movement->MaxWalkSpeed;
    Movement->JumpZVelocity = 540.f;   // ~1.5m, ~2.9m with the double jump (container tops)
    JumpMaxCount = 2;   // double jump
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

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Overlay(TEXT("/Game/VendingTower/FX/M_VT_Impact.M_VT_Impact"));
    ImpactOverlay = Overlay.Object;
    HitFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("HitFlash"));
    HitFlash->SetupAttachment(RootComponent);
    HitFlash->SetMobility(EComponentMobility::Movable);
    HitFlash->SetLightColor(FLinearColor(1.f, 0.42f, 0.15f));
    HitFlash->SetAttenuationRadius(230.f);
    HitFlash->SetCastShadows(false);
    HitFlash->SetIntensity(0.f);

    PrimaryActorTick.bCanEverTick = true;

    // ---- 아트: 자판기 메시와 모션 ----
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> VendingMesh(TEXT("/Game/VendingTower/Characters/Art/SK_VT_Vending.SK_VT_Vending"));
    if (VendingMesh.Succeeded())
    {
        GetMesh()->SetSkeletalMesh(VendingMesh.Object);
        GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        PlaceholderMesh->SetVisibility(false);
        PlaceholderMesh->SetHiddenInGame(true);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedMat(TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Red.MI_VT_Vending_Red"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> BlueMat(TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Blue.MI_VT_Vending_Blue"));
    if (RedMat.Succeeded()) TeamMaterials.Add(RedMat.Object);
    if (BlueMat.Succeeded()) TeamMaterials.Add(BlueMat.Object);
    if (FPackageName::DoesPackageExist(TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Green")))
    {
        static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> GreenMat(TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Green.MI_VT_Vending_Green"));
        if (GreenMat.Succeeded()) TeamMaterials.Add(GreenMat.Get());
    }

    auto LoadAnim = [](const TCHAR* Name) -> UAnimSequence*
    {
        // 경로 문자열이 Get() 까지 살아 있어야 한다 (Finder 는 포인터만 들고 있다)
        const FString Path = FString::Printf(TEXT("/Game/VendingTower/Characters/Art/%s.%s"), Name, Name);
        ConstructorHelpers::FObjectFinderOptional<UAnimSequence> Finder(*Path);
        return Finder.Get();
    };
    IdleAnim = LoadAnim(TEXT("A_VT_Idle"));
    WalkAnim = LoadAnim(TEXT("A_VT_Walk"));
    RunAnim = LoadAnim(TEXT("A_VT_Run"));
    JumpAirAnim = LoadAnim(TEXT("A_VT_JumpAir"));
    JumpLoopAnim = LoadAnim(TEXT("A_VT_JumpLoop"));
    JumpLandAnim = LoadAnim(TEXT("A_VT_JumpLand"));
    KickAnim = LoadAnim(TEXT("A_VT_Kick"));
    GuardAnim = LoadAnim(TEXT("A_VT_Guard"));
    GuardWalkAnim = LoadAnim(TEXT("A_VT_GuardWalk"));
    HitReactAnim = LoadAnim(TEXT("A_VT_HitImpact"));
    if (!HitReactAnim)
    {
        HitReactAnim = LoadAnim(TEXT("A_VT_HitReact"));
    }
    VictoryAnim = LoadAnim(TEXT("A_VT_Victory"));
    KnockDownAnim = LoadAnim(TEXT("A_VT_KnockDown"));
    DieAnim = LoadAnim(TEXT("A_VT_Die"));
    ThrowAnim = LoadAnim(TEXT("A_VT_Throw"));
    for (const TCHAR* Emote : { TEXT("A_VT_Emote1"), TEXT("A_VT_Emote2"), TEXT("A_VT_Emote3"), TEXT("A_VT_Emote4") })
    {
        EmoteAnims.Add(LoadAnim(Emote));   // a missing one leaves its key doing nothing
    }

    // dash: energy shell around the body (M_VT_Energy, see vt_build_content.py "fx")
    DashAura = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DashAura"));
    DashAura->SetupAttachment(RootComponent);
    DashAura->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DashAura->SetCastShadow(false);
    DashAura->SetRelativeScale3D(FVector(1.25f, 1.25f, 2.1f));
    DashAura->SetHiddenInGame(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> AuraSphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> EnergyMat(TEXT("/Game/VendingTower/FX/M_VT_Energy.M_VT_Energy"));
    if (AuraSphere.Succeeded()) DashAura->SetStaticMesh(AuraSphere.Object);
    if (EnergyMat.Succeeded()) DashAura->SetMaterial(0, EnergyMat.Object);
    for (const TCHAR* Name : { TEXT("A_VT_Combo1"), TEXT("A_VT_Combo2"), TEXT("A_VT_Combo3"), TEXT("A_VT_Combo4") })
    {
        if (UAnimSequence* Anim = LoadAnim(Name))
        {
            ComboAnims.Add(Anim);
        }
    }
    // Impact frames measured on the clips (hand/foot furthest out): jab, hook, front kick, spin kick.
    ComboHitTimes = { 0.30f, 0.43f, 0.30f, 0.57f };
    Punch.Cooldown = 0.35f;
    Kick.HitTime = 0.67f;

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
    if (PC->GuardAction)
    {
        Input->BindAction(PC->GuardAction, ETriggerEvent::Started, this, &AVTVendingCharacter::GuardPressed);
        Input->BindAction(PC->GuardAction, ETriggerEvent::Completed, this, &AVTVendingCharacter::GuardReleased);
        Input->BindAction(PC->GuardAction, ETriggerEvent::Canceled, this, &AVTVendingCharacter::GuardReleased);
    }
    if (PC->DashAction) Input->BindAction(PC->DashAction, ETriggerEvent::Started, this, &AVTVendingCharacter::DashPressed);
    if (PC->ThrowAction) Input->BindAction(PC->ThrowAction, ETriggerEvent::Started, this, &AVTVendingCharacter::ThrowPressed);
    if (PC->HookAction) Input->BindAction(PC->HookAction, ETriggerEvent::Started, this, &AVTVendingCharacter::HookPressed);
    void (AVTVendingCharacter::*EmoteHandlers[])() = { &AVTVendingCharacter::Emote1Pressed, &AVTVendingCharacter::Emote2Pressed,
                                                       &AVTVendingCharacter::Emote3Pressed, &AVTVendingCharacter::Emote4Pressed };
    for (int32 i = 0; i < PC->EmoteActions.Num() && i < 4; ++i)
    {
        if (PC->EmoteActions[i]) Input->BindAction(PC->EmoteActions[i], ETriggerEvent::Started, this, EmoteHandlers[i]);
    }
}

void AVTVendingCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTVendingCharacter, bIsGuarding);
    DOREPLIFETIME_CONDITION(AVTVendingCharacter, bPracticeDummy, COND_InitialOnly);
    DOREPLIFETIME(AVTVendingCharacter, Health);
    DOREPLIFETIME(AVTVendingCharacter, bDead);
    DOREPLIFETIME(AVTVendingCharacter, EmoteIndex);
}

void AVTVendingCharacter::Move(const FInputActionValue& Value)
{
    const AController* PC = GetFightController();
    if (!PC || IsHitStunned() || IsAttackLocked() || bDashing || bHookPulling)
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
    if (GetFightController() && !IsHitStunned())
    {
        StopEmote();
        Jump();
    }
}

bool AVTVendingCharacter::CanEmote() const
{
    return GetFightController() && !IsExplorer() && !bDead && !IsHitStunned() && !IsAttackLocked() && !bIsGuarding && !bDashing && !bHookPulling
        && !IsInResultPhase() && !GetCharacterMovement()->IsFalling();
}

void AVTVendingCharacter::EmotePressed(int32 Emote)
{
    if (!EmoteAnims.IsValidIndex(Emote - 1) || !EmoteAnims[Emote - 1] || !CanEmote()) return;
    ServerEmote(static_cast<uint8>(Emote));   // the server decides; the same key again stops it
}

void AVTVendingCharacter::ServerEmote_Implementation(uint8 Emote)
{
    if (Emote == 0)
    {
        EmoteIndex = 0;
    }
    else if (Emote <= 4 && CanEmote())
    {
        EmoteIndex = EmoteIndex == Emote ? 0 : Emote;
    }
    ForceNetUpdate();
}

void AVTVendingCharacter::StopEmote()
{
    if (EmoteIndex == 0) return;
    EmoteIndex = 0;
    if (!HasAuthority()) ServerEmote(0);
}

bool AVTVendingCharacter::CanJumpInternal_Implementation() const
{
    return !IsInResultPhase() && !IsHitStunned() && Super::CanJumpInternal_Implementation();
}

bool AVTVendingCharacter::IsHitStunned() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() < HitStunUntil;
}

bool AVTVendingCharacter::IsAttackLocked() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() < AttackLockUntil;
}

FVector UVTVendingMovementComponent::ConstrainInputAcceleration(const FVector& InputAcceleration) const
{
    const AVTVendingCharacter* Vending = Cast<AVTVendingCharacter>(CharacterOwner);
    if (Vending && Vending->bDashing)
    {
        return Vending->DashDir * GetMaxAcceleration();   // can't stop: always pushing along the dash
    }
    return Vending && (Vending->IsHitStunned() || Vending->IsAttackLocked() || Vending->bHookPulling || Vending->IsInResultPhase())
        ? FVector::ZeroVector : Super::ConstrainInputAcceleration(InputAcceleration);
}

void UVTVendingMovementComponent::PhysicsRotation(float DeltaSeconds)
{
    const AVTVendingCharacter* Vending = Cast<AVTVendingCharacter>(CharacterOwner);
    if (!Vending || (!Vending->IsHitStunned() && !Vending->IsAttackLocked() && !Vending->IsInResultPhase()))
    {
        Super::PhysicsRotation(DeltaSeconds);
    }
}

void AVTVendingCharacter::PunchPressed()
{
    if (GetFightController())
    {
        StopEmote();
        if (bHookPulling)
        {
            EndHook();
            ServerCancelHook();
        }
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

void AVTVendingCharacter::GuardPressed()
{
    if (GetFightController())
    {
        StopEmote();
        if (bHookPulling)
        {
            EndHook();
            ServerCancelHook();
        }
        ServerSetGuarding(true);
    }
}

void AVTVendingCharacter::GuardReleased()
{
    if (bIsGuarding || GetFightController())
    {
        ServerSetGuarding(false);
    }
}

void AVTVendingCharacter::ServerSetGuarding_Implementation(bool bNewGuarding)
{
    if (!HasAuthority())
    {
        return;
    }
    const bool bAllowed = bNewGuarding && GetFightController() != nullptr && !IsExplorer() && !bDead && !bDashing;
    if (bAllowed)
    {
        EmoteIndex = 0;
        CancelPendingHit();
    }
    SetGuardingInternal(bAllowed);
}

void AVTVendingCharacter::SetGuardingInternal(bool bNewGuarding)
{
    if (bIsGuarding == bNewGuarding)
    {
        return;
    }
    bIsGuarding = bNewGuarding;
    ForceNetUpdate();
    OnRep_IsGuarding();
}

void AVTVendingCharacter::OnRep_IsGuarding()
{
    UpdateGuardMovement();
    if (bIsGuarding)
    {
        OneShotUntil = 0.0;
        if (GuardAnim)
        {
            CurrentArtAnim = nullptr;
            PlayArtAnim(GuardAnim, true);
        }
    }
    else if (CurrentArtAnim == GuardAnim)
    {
        CurrentArtAnim = nullptr;
    }
}

void AVTVendingCharacter::StartPracticePunch(AVTVendingCharacter* Target)
{
    if (!HasAuthority() || !bPracticeDummy || !IsValid(Target)) return;
    SetActorRotation(FRotator(0.0, (Target->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.0));
    MulticastPlayAttack(EVTAttackType::Punch, 0);
}

bool AVTVendingCharacter::LandPracticePunch(AVTVendingCharacter* Target)
{
    if (!HasAuthority() || !bPracticeDummy || !IsValid(Target)) return false;
    const FVector Impact = Target->GetActorLocation() - GetActorForwardVector() * 45.f + FVector::UpVector * 25.f;
    const bool bBlocked = Target->bIsGuarding;
    if (bBlocked) Target->MulticastGuardBlock(Impact, this);
    else Target->MulticastHitReact(Impact, this, VTImpact::Select(false, 0));
    const float Stop = bBlocked ? GuardHitStopDuration : HitStopDuration;
    Target->MulticastHitStop(Stop);
    MulticastHitStop(Stop);
    return bBlocked;
}

void AVTVendingCharacter::MakePracticeDummy()
{
    if (!HasAuthority() || GetController()) return;
    bPracticeDummy = true;
    OnRep_PracticeDummy();
}

void AVTVendingCharacter::OnRep_PracticeDummy()
{
    GetCharacterMovement()->DisableMovement();
    // Solo player uses the red skin. The target has no PlayerState or tower.
    if (TeamMaterials.IsValidIndex(1))
    {
        for (int32 Slot = 0; Slot < GetMesh()->GetNumMaterials(); ++Slot)
        {
            GetMesh()->SetMaterial(Slot, TeamMaterials[1]);
        }
        bTeamMaterialSet = true;
    }
}

void AVTVendingCharacter::UpdateGuardMovement()
{
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        if (!bIsGuarding && Movement->MaxWalkSpeed > 0.f && BaseWalkSpeed <= 0.f)
        {
            BaseWalkSpeed = Movement->MaxWalkSpeed;
        }
        const bool bAttacking = GetWorld() && GetWorld()->GetTimeSeconds() < AttackMoveUntil;
        Movement->MaxWalkSpeed = bDashing ? DashSpeed : BaseWalkSpeed * (bIsGuarding ? GuardSpeedScale : 1.f) * (bAttacking ? AttackSpeedScale : 1.f);
        Movement->MaxAcceleration = bDashing ? 30000.f : BaseAcceleration;
    }
}

AController* AVTVendingCharacter::GetFightController() const
{
    AController* PC = GetController();
    const EVTMatchPhase ActivePhase = IsExplorer() && !IsSpectating() ? EVTMatchPhase::Explore : EVTMatchPhase::Fight;
    return VTMatch::IsPlayer(PC) && PC->GetPawn() == this && VTMatch::GetPhase(PC) == ActivePhase ? PC : nullptr;
}

bool AVTVendingCharacter::ShowsEffectsHere() const
{
    return GetNetMode() != NM_DedicatedServer && (!IsExplorer() || VTMatch::IsLocalHuman(this));
}

bool AVTVendingCharacter::IsInResultPhase() const
{
    return VTMatch::GetPhase(GetController()) == EVTMatchPhase::Result;
}

void AVTVendingCharacter::StopForResult()
{
    ClearImpact();
    StopJumping();
    ConsumeMovementInputVector();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->StopActiveMovement();
    Movement->ClearAccumulatedForces();

    if (HasAuthority())
    {
        CancelPendingHit();
        SetGuardingInternal(false);
    }
    if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
    {
        AnimInstance->Montage_Stop(0.f);
    }

    // Keep falling physics and the current velocity until ground contact.
    if (!Movement->IsFalling())
    {
        Movement->DisableMovement();
    }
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
    AController* Attacker = GetFightController();
    const FVTAttackSettings* Attack = GetAttackSettings(AttackType);
    EmoteIndex = 0;   // any attack press ends the emote
    if (!HasAuthority() || !Attacker || !Attack || IsExplorer() || IsHitStunned() || PendingAttacker.IsValid() || bIsGuarding)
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

    // 좌클릭 콤보: 직전 펀치 뒤 ComboWindow 안에 다시 누르면 다음 단계
    uint8 Stage = 0;
    if (AttackType == EVTAttackType::Punch && ComboAnims.Num() > 0)
    {
        const UAnimSequence* Prev = ComboAnims.IsValidIndex(ComboStage) ? ComboAnims[ComboStage].Get() : nullptr;
        const double PrevEnd = LastPunchTime + (Prev ? Prev->GetPlayLength() : 0.0);
        Stage = (Now - LastPunchTime) > 0.05 && Now <= PrevEnd + ComboWindow && LastPunchTime > 0.0
            ? static_cast<uint8>((ComboStage + 1) % ComboAnims.Num()) : 0;
    }
    float HitDelay = Attack->HitTime > 0.f ? Attack->HitTime : FallbackHitDelay;
    if (AttackType == EVTAttackType::Punch && ComboHitTimes.IsValidIndex(Stage) && ComboAnims.Num() > 0)
    {
        HitDelay = ComboHitTimes[Stage];
    }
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
            FMath::Max(0.01f, HitDelay), false);
    }
    MulticastPlayAttack(AttackType, Stage);
}

void AVTVendingCharacter::MulticastPlayAttack_Implementation(EVTAttackType AttackType, uint8 Stage)
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        FName SwingSound = TEXT("SFX_VT_Swing_Kick");
        float Pitch = 0.96f;
        if (AttackType == EVTAttackType::Punch)
        {
            switch (Stage)
            {
            case 0:  SwingSound = TEXT("SFX_VT_Swing_Punch");    Pitch = 1.00f; break;
            case 1:  SwingSound = TEXT("SFX_VT_Swing_Punch");    Pitch = 1.12f; break;
            case 2:  SwingSound = TEXT("SFX_VT_Swing_Kick");     Pitch = 1.06f; break;
            default: SwingSound = TEXT("SFX_VT_Swing_SpinKick"); Pitch = 1.00f; break;
            }
        }
        VTAudio::PlayAt(this, SwingSound, GetActorLocation(), 0.78f, Pitch * FMath::FRandRange(0.95f, 1.05f));
    }

    if (AttackType == EVTAttackType::Punch)
    {
        ComboStage = Stage;
        LastPunchTime = GetWorld()->GetTimeSeconds();
    }

    // 아트 시퀀스 (모든 기기). 몽타주가 지정돼 있으면 몽타주가 우선
    const FVTAttackSettings* Settings = GetAttackSettings(AttackType);
    if (!Settings || !Settings->Montage)
    {
        UAnimSequence* Anim = nullptr;
        if (AttackType == EVTAttackType::Punch)
        {
            Anim = ComboAnims.IsValidIndex(Stage) ? ComboAnims[Stage].Get() : nullptr;
        }
        else
        {
            Anim = KickAnim;
        }
        if (Anim)
        {
            CurrentArtAnim = nullptr;
            PlayArtAnim(Anim, false);
            const double Now = GetWorld()->GetTimeSeconds();
            OneShotUntil = Now + Anim->GetPlayLength();
            AttackMoveUntil = OneShotUntil;   // recovery: slow walk, free turning
            // rooted only until just past the impact
            const float Impact = AttackType == EVTAttackType::Punch && ComboHitTimes.IsValidIndex(Stage) ? ComboHitTimes[Stage] : Kick.HitTime;
            AttackLockUntil = Now + FMath::Min(Anim->GetPlayLength(), Impact + 0.08f);
        }
    }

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

void AVTVendingCharacter::HandleAttackNotify(const USkeletalMeshComponent* NotifyMesh, int32 MontageInstanceId)
{
    if (HasAuthority() && NotifyMesh == GetMesh() && PendingMontageInstanceId != INDEX_NONE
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
    AController* Attacker = PendingAttacker.Get();
    const FVTAttackSettings* Attack = GetAttackSettings(PendingAttack);
    CancelPendingHit();
    if (HasAuthority() && Attacker && Attacker == GetFightController() && Attack)
    {
        DoHitTrace(*Attack, Attacker);
    }
}

void AVTVendingCharacter::DoHitTrace(const FVTAttackSettings& Attack, AController* Attacker)
{
    const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
    const FVector Origin = GetActorLocation();
    const float CapsuleHalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float BottomZ = Origin.Z - CapsuleHalfHeight + AttackTraceBottomClearance;
    const float TopZ = FMath::Max(Origin.Z + AttackTraceTopOffset, BottomZ + Attack.TraceRadius * 2.f);
    const float TraceHalfHeight = (TopZ - BottomZ) * 0.5f;
    const FVector SweepOrigin(Origin.X, Origin.Y, (BottomZ + TopZ) * 0.5f);
    const FVector Start = SweepOrigin + Forward * AttackTraceStart;
    const FVector End = SweepOrigin + Forward * FMath::Max(AttackTraceStart, Attack.TraceEnd);
    const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VTCombat), false, this);
    const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::AllObjects);
    TArray<FHitResult> Hits;
    GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects,
        FCollisionShape::MakeCapsule(Attack.TraceRadius, TraceHalfHeight), QueryParams);

    // An object sweep enumerates targets even when they physically block one another.
    // Keep level geometry that blocks Visibility as the cutoff for the swing, ignoring walkable floor faces.
    float OcclusionTime = TNumericLimits<float>::Max();
    for (const FHitResult& Hit : Hits)
    {
        const AActor* Actor = Hit.GetActor();
        const UPrimitiveComponent* Component = Hit.GetComponent();
        if (Actor && Component && !Actor->IsA<AVTVendingCharacter>()
            && !Actor->IsA<AVTStackItem>() && !Actor->IsA<AVTTower>()
            && Hit.ImpactNormal.Z <= 0.7f
            && Component->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block)
        {
            OcclusionTime = FMath::Min(OcclusionTime, Hit.Time);
        }
    }

    const bool bHeavy = &Attack == &Kick || ComboStage + 1 == ComboAnims.Num();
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
            const AController* TowerOwner = IsValid(Tower) ? Cast<AController>(Tower->GetOwner()) : nullptr;
            const bool bOpponentTower = VTMatch::IsPlayer(TowerOwner) && TowerOwner != Attacker;
            if (IsValid(Tower) && (bOpponentTower || Tower->IsPracticeStack()) && !AffectedActors.Contains(Tower))
            {
                AffectedActors.Add(Tower);
                Tower->ApplyDamageToTop(Attack.Damage, Attacker, bHeavy);
                VTMatch::MarkTowerHit(Attacker, Tower);
                ClientHitConfirm(bHeavy ? 0.85f : 0.5f);
            }
        }
        else if (AVTVendingCharacter* Opponent = Cast<AVTVendingCharacter>(Hit.GetActor()))
        {
            AController* OpponentController = Opponent->GetFightController();
            const bool bOpponent = OpponentController && OpponentController != Attacker;
            if ((bOpponent || Opponent->bPracticeDummy) && !AffectedActors.Contains(Opponent) && !Opponent->bDead)
            {
                AffectedActors.Add(Opponent);
                if (!Opponent->bPracticeDummy)
                {
                    const float Scale = Opponent->bIsGuarding ? Opponent->GuardKnockbackScale : 1.f;
                    Opponent->LaunchCharacter((Forward * Attack.LaunchForward + FVector::UpVector * Attack.LaunchUp) * Scale,
                        true, true);
                }
                const float Stop = Opponent->bIsGuarding ? GuardHitStopDuration : (bHeavy ? HeavyHitStopDuration : HitStopDuration);
                const FVector Impact = Opponent->GetActorLocation() - Forward * 45.f + FVector::UpVector * 25.f;
                if (Opponent->bIsGuarding)
                {
                    Opponent->MulticastGuardBlock(Impact, this);
                }
                else
                {
                    Opponent->MulticastHitReact(Impact, this, VTImpact::Select(&Attack == &Kick, ComboStage));
                }
                if (!Opponent->bIsGuarding)
                {
                    Opponent->ApplyFighterDamage(Attack.Damage, this, false, FVector::ZeroVector);
                }
                Opponent->MulticastHitStop(Stop);
                MulticastHitStop(Stop);
            }
        }
    }
}

void AVTVendingCharacter::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
    if (HasAuthority() && !GetFightController())
    {
        if (PendingAttacker.IsValid())
        {
            CancelPendingHit();
        }
        if (bIsGuarding)
        {
            SetGuardingInternal(false);
        }
    }
    if (GetCharacterMovement()->IsMovingOnGround() && IsInResultPhase())
    {
        GetCharacterMovement()->DisableMovement();
    }
}

void AVTVendingCharacter::UnPossessed()
{
    CancelPendingHit();
    if (HasAuthority() && bIsGuarding)
    {
        SetGuardingInternal(false);
    }
    Super::UnPossessed();
}

void AVTVendingCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelPendingHit();
    Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------- 아트 애니메이션

void AVTVendingCharacter::MulticastGuardBlock_Implementation(FVector_NetQuantize ImpactLocation, AVTVendingCharacter* Source)
{
    PlayImpact(ImpactLocation, Source, EVTImpact::Guard);
}

void AVTVendingCharacter::MulticastHitReact_Implementation(FVector_NetQuantize ImpactLocation, AVTVendingCharacter* Source, EVTImpact Kind)
{
    const double Now = GetWorld()->GetTimeSeconds();
    HitStunUntil = Now + HitStunDuration;
    OneShotUntil = HitStunUntil;
    AttackMoveUntil = 0.0;   // getting hit cancels the swing and its root
    AttackLockUntil = 0.0;
    ConsumeMovementInputVector();
    StopJumping();
    if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
    {
        AnimInstance->Montage_Stop(0.f);
    }
    if (HasAuthority())
    {
        CancelPendingHit();
    }
    if (HitReactAnim)
    {
        CurrentArtAnim = nullptr;
        // start on the flinch so the hit stop freezes a readable pose
        PlayArtAnim(HitReactAnim, false, HitReactAnim->GetPlayLength() / HitStunDuration, HitReactAnim->GetPlayLength() * 0.2f);
    }

    PlayImpact(ImpactLocation, Source, Kind);
}

void AVTVendingCharacter::PlayImpact(const FVector& Location, AVTVendingCharacter* Source, EVTImpact Kind)
{
    if (GetNetMode() == NM_DedicatedServer || IsInResultPhase()) return;
    const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
    if (GS && GS->CurrentPhase == EVTMatchPhase::Result) return;

    const VTImpact::FProfile& Profile = VTImpact::Get(Kind);
    const bool bGuard = Kind == EVTImpact::Guard;
    VTAudio::PlayAt(this, FName(Profile.Sound), Location, bGuard ? .95f : 1.20f, Profile.Pitch);
    AVTHitPopup::Spawn(this, Location, Profile.Word);

    FlashStart = GetWorld()->GetTimeSeconds();
    FlashDuration = Profile.FlashSeconds;
    FlashStrength = Profile.Strength;
    if (!ImpactMaterial && ImpactOverlay)
    {
        ImpactMaterial = UMaterialInstanceDynamic::Create(ImpactOverlay, this);
    }
    if (ImpactMaterial)
    {
        ImpactMaterial->SetVectorParameterValue(TEXT("Tint"), bGuard
            ? FLinearColor(.05f, 3.2f, 4.f) : FLinearColor(2.4f, 2.1f, 1.7f));
        ImpactMaterial->SetScalarParameterValue(TEXT("Guard"), bGuard ? 1.f : 0.f);
        ImpactMaterial->SetScalarParameterValue(TEXT("Strength"), FlashStrength);
        GetMesh()->SetOverlayMaterial(ImpactMaterial);
    }
    HitFlash->SetWorldLocation(Location);
    HitFlash->SetIntensity(bGuard ? 0.f : HitFlashIntensity);

    const FVector Direction = (GetActorLocation() - Location).GetSafeNormal2D();
    StartImpactRecoil(Profile.TargetDegrees, Profile.RecoilSeconds, Direction);
    if (IsValid(Source))
    {
        Source->StartImpactRecoil(Profile.AttackerDegrees, Profile.RecoilSeconds, FVector::ZeroVector);
    }
}

void AVTVendingCharacter::StartImpactRecoil(float Degrees, float Duration, FVector Direction)
{
    const APlayerController* PC = Cast<APlayerController>(GetFightController());
    if (Degrees <= 0.f || !PC || !PC->IsLocalController() || PC->GetViewTarget() != this) return;
    Degrees *= .5f * VTUserSettings::GetImpactShake();
    const double Now = GetWorld()->GetTimeSeconds();
    if (Degrees <= RecoilDegrees * FMath::Abs(VTImpact::Pulse(Now - RecoilStart, RecoilDuration))) return;
    RecoilStart = Now;
    RecoilDegrees = Degrees;
    RecoilDuration = Duration;
    RecoilDirection = Direction;
}

void AVTVendingCharacter::ClientHitConfirm_Implementation(float Strength)
{
    PlayHitConfirmShake(Strength);
}

void AVTVendingCharacter::PlayHitConfirmShake(float Strength)
{
    const APlayerController* PC = Cast<APlayerController>(GetFightController());
    if (!PC || !PC->IsLocalController() || PC->GetViewTarget() != this || !FMath::IsFinite(Strength)) return;
    Strength = FMath::Clamp(Strength, 0.f, 1.5f) * .5f * VTUserSettings::GetImpactShake();
    if (Strength <= 0.f) return;
    const double Now = GetWorld()->GetRealTimeSeconds();
    // a new hit only takes over when it is at least as strong as what is left of the last one
    const float Left = ShakeDuration > 0.f ? ShakeStrength * FMath::Square(1.f - FMath::Clamp(static_cast<float>(Now - ShakeStart) / ShakeDuration, 0.f, 1.f)) : 0.f;
    if (Strength < Left) return;
    ShakeStart = Now;
    ShakeStrength = Strength;
    ShakeDuration = FMath::Lerp(.16f, .28f, FMath::Clamp(Strength, 0.f, 1.f));
    ShakeSeed = FMath::FRandRange(0.f, 2.f * PI);
}

void AVTVendingCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    if (ShakeDuration > 0.f)
    {
        // hit confirm: a short, quickly fading jitter of the view (never the pawn, boom or input)
        const float Age = static_cast<float>(GetWorld()->GetRealTimeSeconds() - ShakeStart);
        if (Age >= ShakeDuration || Age < 0.f)
        {
            ShakeDuration = 0.f;
        }
        else
        {
            const float Amp = ShakeStrength * FMath::Square(1.f - Age / ShakeDuration);
            const float T = Age * 46.f + ShakeSeed;
            const FRotationMatrix View(OutResult.Rotation);
            OutResult.Location += View.GetUnitAxis(EAxis::Y) * (FMath::Sin(T) * 6.f * Amp)
                + View.GetUnitAxis(EAxis::Z) * (FMath::Sin(T * 1.37f + 1.1f) * 4.5f * Amp);
            OutResult.Rotation.Roll += FMath::Sin(T * .83f + 2.3f) * 1.6f * Amp;
            OutResult.Rotation.Pitch += FMath::Sin(T * 1.21f) * .6f * Amp;
        }
    }
    if (RecoilDuration <= 0.f) return;
    const float Age = GetWorld()->GetTimeSeconds() - RecoilStart;
    const APlayerController* PC = Cast<APlayerController>(GetFightController());
    if (Age >= RecoilDuration || !PC || !PC->IsLocalController() || PC->GetViewTarget() != this)
    {
        RecoilDuration = 0.f;
        return;
    }
    // Apply to this frame's view only. Never rotate the pawn, boom or input.
    const float Angle = RecoilDegrees * VTImpact::Pulse(Age, RecoilDuration);
    const FVector Right = FRotationMatrix(OutResult.Rotation).GetUnitAxis(EAxis::Y);
    const float Side = .8f * FVector::DotProduct(Right, RecoilDirection);
    OutResult.Rotation.Pitch += Angle * FMath::Sqrt(1.f - Side * Side);
    OutResult.Rotation.Yaw += Angle * Side;
}

void AVTVendingCharacter::MulticastHitStop_Implementation(float Duration)
{
    if (!FMath::IsFinite(Duration) || Duration <= 0.f) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bAlreadyStopped = GetWorldTimerManager().IsTimerActive(HitStopTimer);
    const double Add = bAlreadyStopped ? FMath::Max(0.0, Now + Duration - (Now + GetWorldTimerManager().GetTimerRemaining(HitStopTimer))) : Duration;
    // timed states run on world time: push them back by the frozen time
    if (HitStunUntil > Now) HitStunUntil += Add;
    if (OneShotUntil > Now) OneShotUntil += Add;
    if (AttackMoveUntil > Now) AttackMoveUntil += Add;
    if (AttackLockUntil > Now) AttackLockUntil += Add;
    if (LastPunchTime > 0.0) LastPunchTime += Add;
    if (HasAuthority())
    {
        if (NextPunchTime > Now) NextPunchTime += Add;
        if (NextKickTime > Now) NextKickTime += Add;
    }
    CustomTimeDilation = 0.02f;
    GetWorldTimerManager().SetTimer(HitStopTimer, this, &AVTVendingCharacter::EndHitStop, Duration, false);
}

void AVTVendingCharacter::EndHitStop()
{
    CustomTimeDilation = 1.f;
}

void AVTVendingCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    if (GetNetMode() != NM_DedicatedServer)
    {
        VTAudio::PlayAt(this, TEXT("SFX_VT_Jump"), GetActorLocation(), 0.72f, FMath::FRandRange(0.95f, 1.07f));
    }
}

void AVTVendingCharacter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (GetNetMode() != NM_DedicatedServer)
    {
        VTAudio::PlayAt(this, TEXT("SFX_VT_Land"), GetActorLocation(), 0.85f, FMath::FRandRange(0.93f, 1.06f));
    }
}

void AVTVendingCharacter::ClearImpact()
{
    RecoilDuration = 0.f;
    FlashDuration = 0.f;
    HitFlash->SetIntensity(0.f);
    if (ImpactMaterial && GetMesh()->GetOverlayMaterial() == ImpactMaterial)
    {
        GetMesh()->SetOverlayMaterial(nullptr);
    }
}

void AVTVendingCharacter::UpdateHitFlash()
{
    if (FlashDuration <= 0.f) return;
    const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
    if (IsInResultPhase() || (GS && GS->CurrentPhase == EVTMatchPhase::Result))
    {
        ClearImpact();
        return;
    }
    // World time advances during the character's hit stop.
    const float Age = GetWorld()->GetTimeSeconds() - FlashStart;
    const float Fade = 1.f - FMath::SmoothStep(.015f, FlashDuration, Age);
    if (HitFlash->Intensity > 0.f) HitFlash->SetIntensity(HitFlashIntensity * Fade);
    if (ImpactMaterial) ImpactMaterial->SetScalarParameterValue(TEXT("Strength"), FlashStrength * Fade);
    if (Age >= FlashDuration)
    {
        FlashDuration = 0.f;
        if (ImpactMaterial && GetMesh()->GetOverlayMaterial() == ImpactMaterial)
        {
            GetMesh()->SetOverlayMaterial(nullptr);
        }
    }
}

void AVTVendingCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateHitFlash();
    UpdateTeamMaterial();
    UpdateSkills(DeltaSeconds);
    UpdateGuardMovement();   // also slows the walk while an attack plays
    UpdateArtAnim();
}

void AVTVendingCharacter::PlayArtAnim(UAnimSequence* Anim, bool bLoop, float PlayRate, float StartPosition)
{
    USkeletalMeshComponent* SkelMesh = GetMesh();
    if (!Anim || !SkelMesh || !SkelMesh->GetSkeletalMeshAsset() || Anim == CurrentArtAnim)
    {
        return;
    }
    CurrentArtAnim = Anim;
    SkelMesh->PlayAnimation(Anim, bLoop);
    SkelMesh->SetPlayRate(PlayRate);
    SkelMesh->SetPosition(StartPosition, false);
}

void AVTVendingCharacter::UpdateArtAnim()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bFalling = Movement->IsFalling();
    const bool bJustLanded = bWasFalling && Movement->IsMovingOnGround();
    bWasFalling = bFalling;

    const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
    const bool bResult = GS && GS->CurrentPhase == EVTMatchPhase::Result;
    // Finish the fall before switching to the result pose.
    if (bResult && !bFalling)
    {
        const bool bWon = GS->WinnerPlayerState && GS->WinnerPlayerState == GetPlayerState();
        PlayArtAnim(bWon && VictoryAnim ? VictoryAnim.Get() : IdleAnim.Get(), true);
        return;
    }

    if (!bResult && bIsGuarding && GuardAnim)
    {
        // Moving while guarding: walk legs with guard arms (A_VT_GuardWalk).
        const float GuardSpeed = GetVelocity().Size2D();
        if (GuardWalkAnim && GuardSpeed > 30.f && !bFalling)
        {
            const float GuardRate = FMath::Clamp(GuardSpeed / 190.f, 0.55f, 1.35f);
            PlayArtAnim(GuardWalkAnim.Get(), true, GuardRate);
            GetMesh()->SetPlayRate(GuardRate);
        }
        else
        {
            PlayArtAnim(GuardAnim.Get(), true);
        }
        return;
    }

    if (!bResult && Now < OneShotUntil)
    {
        return;
    }
    if (!bResult && EmoteIndex > 0 && EmoteAnims.IsValidIndex(EmoteIndex - 1) && EmoteAnims[EmoteIndex - 1])
    {
        // moving keeps the emote: the pose just slides along with the body
        PlayArtAnim(EmoteAnims[EmoteIndex - 1].Get(), true);
        return;
    }
    if (bDashing && RunAnim)
    {
        PlayArtAnim(RunAnim, true, 2.2f);   // legs a blur
        GetMesh()->SetPlayRate(2.2f);
        return;
    }
    if (bHookPulling && JumpAirAnim)
    {
        PlayArtAnim(JumpAirAnim, false, 0.f, JumpAirAnim->GetPlayLength() * 0.35f);
        return;
    }

    if (bFalling)
    {
        if (JumpAirAnim)
        {
            PlayArtAnim(JumpAirAnim, false, 0.f);
            const float JumpSpeed = FMath::Max(1.f, Movement->JumpZVelocity);
            const float Progress = FMath::Clamp((JumpSpeed - GetVelocity().Z) / (2.f * JumpSpeed), 0.0, 1.0);
            const float Position = Progress * JumpAirAnim->GetPlayLength();
            // Keep the pose at the end of long falls and avoid rewinding on network corrections.
            // A new (double) jump restarts the clip; otherwise never rewind.
            const bool bJustJumped = GetVelocity().Z > JumpSpeed * 0.9f;
            GetMesh()->SetPosition(bJustJumped ? Position : FMath::Max(GetMesh()->GetPosition(), Position), false);
        }
        else
        {
            PlayArtAnim(JumpLoopAnim, false);
        }
        return;
    }
    if (bJustLanded && JumpLandAnim)
    {
        PlayArtAnim(JumpLandAnim, false);
        OneShotUntil = Now + FMath::Min(JumpLandAnim->GetPlayLength(), 0.35f);
        return;
    }

    const float GroundSpeed = GetVelocity().Size2D();
    // Hysteresis keeps small corrections from switching repeatedly between walk and run.
    const float RunThreshold = CurrentArtAnim == RunAnim ? 240.f : 290.f;
    UAnimSequence* Locomotion = GroundSpeed <= 30.f ? IdleAnim.Get()
        : RunAnim && GroundSpeed >= RunThreshold ? RunAnim.Get() : WalkAnim.Get();
    const float PlayRate = GroundSpeed <= 30.f ? 1.f
        : FMath::Clamp(GroundSpeed / (Locomotion == RunAnim ? 500.f : 190.f), 0.55f, 1.35f);
    if (GroundSpeed > 30.f && GetNetMode() != NM_DedicatedServer && Now >= NextFootstepTime)
    {
        NextFootstepTime = Now + (Locomotion == RunAnim ? 0.28 : 0.38);
        VTAudio::PlayAt(this, TEXT("SFX_VT_Footstep"), GetActorLocation(), 0.32f, FMath::FRandRange(0.90f, 1.10f));
    }
    PlayArtAnim(Locomotion, true, PlayRate);
    GetMesh()->SetPlayRate(PlayRate);
}

void AVTVendingCharacter::UpdateTeamMaterial()
{
    if (bTeamMaterialSet || IsExplorer() || TeamMaterials.Num() == 0 || !GetMesh()->GetSkeletalMeshAsset())
    {
        return;
    }
    const APlayerState* PS = GetPlayerState();
    const AGameStateBase* GS = GetWorld()->GetGameState();
    if (!PS || !GS)
    {
        return;
    }
    // PlayerId 가 작은 쪽(먼저 들어온 쪽, 보통 호스트)이 빨강. 모든 기기에서 같은 결과
    int32 Index = 0;
    for (const APlayerState* Other : GS->PlayerArray)
    {
        if (Other && Other != PS && Other->GetPlayerId() < PS->GetPlayerId())
        {
            ++Index;
        }
    }
    Index %= TeamMaterials.Num();
    for (int32 Slot = 0; Slot < GetMesh()->GetNumMaterials(); ++Slot)
    {
        GetMesh()->SetMaterial(Slot, TeamMaterials[Index]);
    }
    bTeamMaterialSet = true;
}
