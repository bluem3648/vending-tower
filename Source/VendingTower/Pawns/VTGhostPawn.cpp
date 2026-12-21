#include "VTGhostPawn.h"

#include "../VTAudio.h"
#include "../VTPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TriggerBox.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName BuildableTag(TEXT("Buildable"));
    // room the tower needs above its anchor: no wall, prop or roof edge inside it
    const FVector GhostTowerClearance(45.f, 45.f, 110.f);
    constexpr float GhostTowerClearanceLift = 15.f;
    const FName ExploreBoundsTag(TEXT("VTExploreBounds"));
    const FName PreviewColorParameter(TEXT("Color"));
    constexpr double PreviewInterval = 0.1;
    constexpr double CandidateInterval = 0.2;
    constexpr double SurfaceTolerance = 5.0;
}

AVTGhostPawn::AVTGhostPawn()
{
    bAddDefaultMovementBindings = false;
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;
    AddTickPrerequisiteComponent(GetMovementComponent());

    GetCollisionComponent()->SetCollisionProfileName(TEXT("NoCollision"));
    GetMeshComponent()->SetCollisionProfileName(TEXT("NoCollision"));
    GetMeshComponent()->SetOwnerNoSee(false);
    GetMeshComponent()->SetOnlyOwnerSee(true);
    GetMeshComponent()->SetCastShadow(false);

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> TranslucentMaterial(
        TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent"));
    if (TranslucentMaterial.Succeeded())
    {
        GetMeshComponent()->SetMaterial(0, TranslucentMaterial.Object);
    }

    // the floating ghost looks like our character instead of a ball
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> GhostMesh(TEXT("/Game/VendingTower/Characters/Art/SK_VT_Vending.SK_VT_Vending"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> GhostFloat(TEXT("/Game/VendingTower/Characters/Art/A_VT_GhostFloat.A_VT_GhostFloat"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostMaterial(TEXT("/Game/VendingTower/FX/M_VT_Ghost.M_VT_Ghost"));
    GhostBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("GhostBody"));
    GhostBody->SetupAttachment(GetRootComponent());
    GhostBody->SetRelativeLocation(FVector(0.0, 0.0, -90.0));
    GhostBody->SetCollisionProfileName(TEXT("NoCollision"));
    GhostBody->SetCastShadow(false);
    GhostBody->SetOnlyOwnerSee(true);
    if (GhostMesh.Succeeded() && GhostMaterial.Succeeded())
    {
        GhostBody->SetSkeletalMesh(GhostMesh.Object);
        GhostBodyMaterial = GhostMaterial.Object;
        GhostBody->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        if (GhostFloat.Succeeded())
        {
            GhostBody->AnimationData.AnimToPlay = GhostFloat.Object;
            GhostBody->AnimationData.bSavedLooping = true;
            GhostBody->AnimationData.bSavedPlaying = true;
            GhostBody->AnimationData.SavedPlayRate = 0.8f;
        }
        GetMeshComponent()->SetVisibility(false);   // the old ball
    }
    else
    {
        GhostBody->SetVisibility(false);
    }

    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(GetRootComponent());
    SpringArm->SetRelativeLocation(FVector(0.0, 0.0, 70.0));
    SpringArm->TargetArmLength = 280.f;
    SpringArm->bUsePawnControlRotation = true;
    SpringArm->bDoCollisionTest = false;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);

    AnchorPreview = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnchorPreview"));
    AnchorPreview->SetupAttachment(GetRootComponent());
    AnchorPreview->SetAbsolute(true, true, false);
    AnchorPreview->SetRelativeScale3D(FVector(1.0, 1.0, 0.02));
    AnchorPreview->SetCollisionProfileName(TEXT("NoCollision"));
    AnchorPreview->SetOnlyOwnerSee(true);
    AnchorPreview->SetCastShadow(false);
    AnchorPreview->SetVisibility(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> DiskMesh(TEXT("/Engine/BasicShapes/Cylinder"));
    if (DiskMesh.Succeeded())
    {
        AnchorPreview->SetStaticMesh(DiskMesh.Object);
    }
    if (TranslucentMaterial.Succeeded())
    {
        AnchorPreview->SetMaterial(0, TranslucentMaterial.Object);
    }
}

void AVTGhostPawn::BeginPlay()
{
    Super::BeginPlay();
    SpawnLocation = GetActorLocation();
    if (GhostBodyMaterial)
    {
        for (int32 Slot = 0; Slot < GhostBody->GetNumMaterials(); ++Slot)
        {
            GhostBody->SetMaterial(Slot, GhostBodyMaterial);
        }
    }
    ExploreBounds = FBox::BuildAABB(SpawnLocation, ExploreHalfExtent.GetAbs());
    for (TActorIterator<ATriggerBox> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(ExploreBoundsTag))
        {
            const FBox MapBounds = It->GetComponentsBoundingBox(true);
            if (MapBounds.IsValid)
            {
                ExploreBounds = MapBounds;
                break;
            }
        }
    }

    // The listen server still has every authoritative ghost, including BP visuals.
    TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
    for (UPrimitiveComponent* Primitive : Primitives)
    {
        Primitive->SetOnlyOwnerSee(true);
        Primitive->SetCastShadow(false);
    }
}

void AVTGhostPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (IsLocallyControlled())
    {
        VTAudio::SetGhostLoop(this, false);
    }
    Super::EndPlay(EndPlayReason);
}

void AVTGhostPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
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
        Input->BindAction(PC->MoveAction, ETriggerEvent::Triggered, this, &AVTGhostPawn::Move);
    }
    if (PC->LookAction)
    {
        Input->BindAction(PC->LookAction, ETriggerEvent::Triggered, this, &AVTGhostPawn::Look);
    }
    if (PC->MouseLookAction && PC->MouseLookAction != PC->LookAction)
    {
        Input->BindAction(PC->MouseLookAction, ETriggerEvent::Triggered, this, &AVTGhostPawn::Look);
    }
    if (PC->FlyUpDownAction)
    {
        Input->BindAction(PC->FlyUpDownAction, ETriggerEvent::Triggered, this, &AVTGhostPawn::FlyUpDown);
    }
    if (PC->ConfirmAction)
    {
        Input->BindAction(PC->ConfirmAction, ETriggerEvent::Started, this, &AVTGhostPawn::ConfirmAnchor);
    }
}

bool AVTGhostPawn::IsExploring() const
{
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    return PC && PC->GetPawn() == this && PC->GetGameplayPhase() == EVTMatchPhase::Explore;
}

void AVTGhostPawn::Move(const FInputActionValue& Value)
{
    if (IsExploring())
    {
        const FVector2D Axis = Value.Get<FVector2D>();
        const FRotationMatrix Heading(FRotator(0.0, GetControlRotation().Yaw, 0.0));
        AddMovementInput(Heading.GetUnitAxis(EAxis::X), Axis.Y);
        AddMovementInput(Heading.GetUnitAxis(EAxis::Y), Axis.X);
    }
}

void AVTGhostPawn::Look(const FInputActionValue& Value)
{
    if (IsExploring())
    {
        const FVector2D Axis = Value.Get<FVector2D>();
        AddControllerYawInput(Axis.X);
        AddControllerPitchInput(Axis.Y);
    }
}

void AVTGhostPawn::FlyUpDown(const FInputActionValue& Value)
{
    if (IsExploring())
    {
        AddMovementInput(FVector::UpVector, Value.Get<float>());
    }
}

void AVTGhostPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsLocallyControlled() && GhostBody)
    {
        // the floating body turns to where the camera looks
        GhostBody->SetWorldRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f));
    }
    if (!IsLocallyControlled() || !IsExploring())
    {
        AnchorPreview->SetVisibility(false);
        if (IsLocallyControlled())
        {
            VTAudio::SetGhostLoop(this, false);
        }
        return;
    }
    VTAudio::SetGhostLoop(this, true, 0.14f);

    const FVector Location = GetActorLocation();
    const FVector ClampedLocation = ExploreBounds.GetClosestPointTo(Location);
    if (Location != ClampedLocation)
    {
        SetActorLocation(ClampedLocation);
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPreviewTime)
    {
        return;
    }
    NextPreviewTime = Now + PreviewInterval;

    FHitResult Hit;
    const bool bHasFloor = TraceBelowPawn(Hit);
    AnchorPreview->SetVisibility(bHasFloor);
    if (!bHasFloor)
    {
        return;
    }

    const bool bBuildable = IsBuildableHit(Hit);
    AnchorPreview->SetWorldLocationAndRotation(
        Hit.ImpactPoint + Hit.ImpactNormal * 2.0, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
    if (!PreviewMaterial)
    {
        PreviewMaterial = AnchorPreview->CreateDynamicMaterialInstance(0);
    }
    if (PreviewMaterial)
    {
        PreviewMaterial->SetVectorParameterValue(PreviewColorParameter,
            bBuildable ? FLinearColor(0.05f, 1.f, 0.15f, 0.5f) : FLinearColor(1.f, 0.05f, 0.05f, 0.5f));
    }
    if (bBuildable && Now >= NextCandidateTime)
    {
        NextCandidateTime = Now + CandidateInterval;
        Server_SetAnchorCandidate(FVector_NetQuantize10(Hit.ImpactPoint));
    }
}

bool AVTGhostPawn::TraceFloor(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(VTGhostFloor), false, this);
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
}

bool AVTGhostPawn::TraceBelowPawn(FHitResult& Hit) const
{
    const FVector Start = GetActorLocation();
    return TraceFloor(Start, Start - FVector::UpVector * FloorTraceDistance, Hit);
}

bool AVTGhostPawn::IsBuildableHit(const FHitResult& Hit) const
{
    const AActor* Floor = Hit.GetActor();
    return !Hit.bStartPenetrating
        && IsValid(Floor)
        && Floor->ActorHasTag(BuildableTag)
        && Hit.ImpactNormal.Z >= MinFloorNormalZ
        && ExploreBounds.IsInsideOrOn(Hit.ImpactPoint)
        && !GetWorld()->OverlapAnyTestByObjectType(
            Hit.ImpactPoint + FVector(0.f, 0.f, GhostTowerClearanceLift + GhostTowerClearance.Z),
            FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
            FCollisionShape::MakeBox(GhostTowerClearance),
            FCollisionQueryParams(SCENE_QUERY_STAT(VTGhostClearance), false, this))    // overlapping a wall
        && HasFighterRoom(Hit.ImpactPoint);
}

bool AVTGhostPawn::HasFighterRoom(const FVector& Anchor) const
{
    // A fighter has to be able to stand right next to the tower (to stack it and to attack it).
    // A gap between containers the character can't squeeze into is no tower spot.
    constexpr float FighterRadius = 52.f;      // character capsule 50 x 90, plus a hair
    constexpr float FighterHalfHeight = 90.f;
    const float Reach = GhostTowerClearance.X + FighterRadius + 8.f;
    FCollisionObjectQueryParams Blockers(ECC_WorldStatic);
    Blockers.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostFighterRoom), false, this);
    for (int32 Step = 0; Step < 8; ++Step)
    {
        const float Angle = Step * UE_PI / 4.f;
        const FVector Spot = Anchor + FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, 0.f);
        // ground to stand on, about level with the tower
        FHitResult Ground;
        if (!GetWorld()->LineTraceSingleByChannel(Ground, Spot + FVector(0, 0, 60), Spot - FVector(0, 0, 80), ECC_Visibility, Query)
            || Ground.ImpactNormal.Z < 0.7f)
        {
            continue;
        }
        const FVector Body = Ground.ImpactPoint + FVector(0.f, 0.f, FighterHalfHeight + 8.f);
        if (!GetWorld()->OverlapAnyTestByObjectType(Body, FQuat::Identity, Blockers,
            FCollisionShape::MakeCapsule(FighterRadius, FighterHalfHeight), Query))
        {
            return true;
        }
    }
    return false;
}

bool AVTGhostPawn::ValidateAnchor(const FVector& Location, FVector& ValidatedLocation) const
{
    if (!HasAuthority() || !IsExploring() || GetOwner() != GetController() || Location.ContainsNaN())
    {
        return false;
    }

    // Allow the small discrepancy introduced by network quantization at the bounds.
    if (!ExploreBounds.ExpandBy(0.1).IsInsideOrOn(Location))
    {
        return false;
    }

    FHitResult Hit;
    const FVector Sample = ExploreBounds.GetClosestPointTo(Location);
    const FVector Probe = FVector::UpVector * SurfaceTolerance;
    if (!TraceFloor(Sample + Probe, Sample - Probe, Hit) || !IsBuildableHit(Hit))
    {
        return false;
    }
    ValidatedLocation = Hit.ImpactPoint;
    return true;
}

void AVTGhostPawn::ConfirmAnchor()
{
    if (!IsExploring())
    {
        return;
    }
    FHitResult Hit;
    if (TraceBelowPawn(Hit) && IsBuildableHit(Hit))
    {
        VTAudio::Play2D(this, TEXT("SFX_VT_AnchorConfirm"), 0.85f);
        Server_ConfirmAnchor(FVector_NetQuantize10(Hit.ImpactPoint));
    }
    else
    {
        VTAudio::Play2D(this, TEXT("SFX_VT_AnchorInvalid"), 0.72f);
    }
}

void AVTGhostPawn::Server_SetAnchorCandidate_Implementation(FVector_NetQuantize10 Location)
{
    FVector ValidatedLocation;
    if (ValidateAnchor(Location, ValidatedLocation))
    {
        AnchorCandidate = ValidatedLocation;
    }
}

void AVTGhostPawn::Server_ConfirmAnchor_Implementation(FVector_NetQuantize10 Location)
{
    FVector ValidatedLocation;
    if (ValidateAnchor(Location, ValidatedLocation))
    {
        ConfirmedAnchor = ValidatedLocation;
    }
}

FVector AVTGhostPawn::GetTowerAnchor_Implementation() const
{
    if (ConfirmedAnchor.IsSet())
    {
        return ConfirmedAnchor.GetValue();
    }
    return AnchorCandidate.Get(SpawnLocation);
}
