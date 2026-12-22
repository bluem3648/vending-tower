#include "VTGhostPawn.h"
#include "../AI/VTBotController.h"

#include "../VTAudio.h"
#include "../VTPlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/TriggerBox.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // room the tower needs above its anchor: no wall, prop or roof edge inside it
    const FVector GhostTowerClearance(45.f, 45.f, 110.f);
    constexpr float GhostTowerClearanceLift = 15.f;
    const FName ExploreBoundsTag(TEXT("VTExploreBounds"));
    const FName PreviewColorParameter(TEXT("Color"));
    constexpr double PreviewInterval = 0.1;
    constexpr double CandidateInterval = 0.2;
    constexpr double SurfaceTolerance = 5.0;

    // The tower base may rest on bumps up to this high above the point aimed at.
    constexpr float MaxBump = 60.f;
    // It may also slide this far off the point aimed at to clear a wall. Less than the base radius (50),
    // so it still stands on that point.
    constexpr float MaxNudge = 45.f;

    // Fighter body and moves, from AVTVendingCharacter: capsule 50 x 90, double jump 2.9m.
    constexpr float FighterRadius = 52.f;
    constexpr float FighterHalfHeight = 90.f;
    // A jumping fighter still hits the bottom item from ground this far below the tower.
    constexpr float JumpAttackDrop = 330.f;
    constexpr float WalkableNormalZ = 0.7f;

    FCollisionObjectQueryParams SolidObjects()
    {
        FCollisionObjectQueryParams Objects(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }
}

AVTGhostPawn::AVTGhostPawn(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bOnlyRelevantToOwner = true;

    // explorers pass through each other and never push each other's camera
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> TranslucentMaterial(
        TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostMaterial(TEXT("/Game/VendingTower/FX/M_VT_Ghost.M_VT_Ghost"));
    GhostBodyMaterial = GhostMaterial.Object;

    AnchorPreview = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnchorPreview"));
    AnchorPreview->SetupAttachment(GetRootComponent());
    AnchorPreview->SetAbsolute(true, true, false);
    AnchorPreview->SetRelativeScale3D(FVector(1.0, 1.0, 0.02));
    AnchorPreview->SetCollisionProfileName(TEXT("NoCollision"));
    AnchorPreview->SetOnlyOwnerSee(true);
    AnchorPreview->SetCastShadow(false);
    AnchorPreview->SetVisibility(false);
    AnchorPreview->SetTranslucentSortPriority(1);    // stays visible through our own see-through body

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
    FeetLocation = GetActorLocation() - FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    {
        FHitResult Below;
        if (TraceFloor(FeetLocation, FeetLocation - FVector::UpVector * FloorTraceDistance, Below)) FeetLocation = Below.ImpactPoint;
    }
    if (GhostBodyMaterial)
    {
        for (int32 Slot = 0; Slot < GetMesh()->GetNumMaterials(); ++Slot)
        {
            GetMesh()->SetMaterial(Slot, GhostBodyMaterial);
        }
    }
    ExploreBounds = FBox::BuildAABB(GetActorLocation(), ExploreHalfExtent.GetAbs());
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

void AVTGhostPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    if (!Input || !PC)
    {
        return;
    }

    if (PC->ConfirmAction)
    {
        Input->BindAction(PC->ConfirmAction, ETriggerEvent::Started, this, &AVTGhostPawn::ConfirmAnchor);
    }
}

bool AVTGhostPawn::IsExploring() const
{
    const AController* PC = GetController();
    return VTMatch::IsPlayer(PC) && PC->GetPawn() == this && VTMatch::GetPhase(PC) == EVTMatchPhase::Explore;
}

void AVTGhostPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetCharacterMovement()->IsMovingOnGround())
    {
        FeetLocation = GetActorLocation() - FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    }
    if (!VTMatch::IsLocalHuman(this) || !IsExploring())
    {
        AnchorPreview->SetVisibility(false);
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPreviewTime)
    {
        return;
    }
    NextPreviewTime = Now + PreviewInterval;

    FHitResult Hit;
    const bool bHasFloor = TraceAimedSurface(Hit);
    AnchorPreview->SetVisibility(bHasFloor);
    if (!bHasFloor)
    {
        return;
    }

    FVector Anchor;
    const bool bBuildable = ResolveAnchor(Hit, Anchor) && CanPlaceFrom(Anchor);
    if (bBuildable)
    {
        AnchorPreview->SetWorldLocationAndRotation(Anchor + FVector::UpVector * 2.0, FRotator::ZeroRotator);   // where the tower will stand
    }
    else
    {
        AnchorPreview->SetWorldLocationAndRotation(
            Hit.ImpactPoint + Hit.ImpactNormal * 2.0, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
    }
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

bool AVTGhostPawn::TraceAimedSurface(FHitResult& Hit) const
{
    const FVector Body = GetActorLocation();
    const FVector Aim = GetAimPoint();
    if (FVector::Dist(Aim, Body) <= PlaceRange)
    {
        // straight at a floor, a ledge or the top of a prop
        if (TraceFloor(Aim + FVector::UpVector * 15.0, Aim - FVector::UpVector * 15.0, Hit)
            && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= MinFloorNormalZ)
        {
            return true;
        }
    }
    // at a wall, or beyond reach: whatever is below that point, just in front of the wall
    const FVector Toward = (Aim - Body).GetClampedToMaxSize(PlaceRange);
    FVector Point = Body + Toward;
    FHitResult Wall;
    if (TraceFloor(Body, Point, Wall)) Point = Wall.ImpactPoint;
    Point -= Toward.GetSafeNormal() * 12.0;
    return TraceFloor(Point, Point - FVector::UpVector * FloorTraceDistance, Hit);
}

bool AVTGhostPawn::CanPlaceFrom(const FVector& Anchor) const
{
    // close by, and no higher than a jump attack reaches from where the explorer last stood.
    // The slack covers sliding off walls and the lag between the player's machine and the server.
    constexpr double Slack = 100.0;
    return FVector::Dist2D(Anchor, GetActorLocation()) <= PlaceRange + Slack
        && Anchor.Z <= FeetLocation.Z + JumpAttackDrop + 5.0;
}

bool AVTGhostPawn::ResolveAnchor(const FHitResult& Hit, FVector& OutAnchor) const
{
    if (Hit.bStartPenetrating || !IsValid(Hit.GetActor())
        || Hit.ImpactNormal.Z < MinFloorNormalZ
        || !ExploreBounds.IsInsideOrOn(Hit.ImpactPoint))
    {
        return false;
    }

    // Rest the base on the highest bump under it. Next to a wall, slide it off the wall a little.
    // The spot with the smallest lift and slide wins.
    struct FSpot { FVector Location; double Cost; };
    TArray<FSpot, TInlineAllocator<25>> Spots;
    const auto TrySpot = [&](const FVector& Offset)
    {
        constexpr float Skin = 2.f;
        const FCollisionShape Base = FCollisionShape::MakeBox(FVector(GhostTowerClearance.X, GhostTowerClearance.Y, Skin));
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostClearance), false, this);
        const FVector Aim = Hit.ImpactPoint + Offset;
        FVector Location = Aim;
        FHitResult Rest;
        if (GetWorld()->SweepSingleByObjectType(Rest, Aim + FVector::UpVector * (MaxBump + Skin * 2.f), Aim + FVector::UpVector * Skin,
            FQuat::Identity, SolidObjects(), Base, Query))
        {
            if (Rest.bStartPenetrating) return;    // a wall, not a bump
            Location.Z = FMath::Max(Aim.Z, Rest.Location.Z - Skin);
            if (Location.Z - Aim.Z < 1.0) Location.Z = Aim.Z;
        }
        if (!ExploreBounds.IsInsideOrOn(Location)
            || GetWorld()->OverlapAnyTestByObjectType(
                Location + FVector::UpVector * (GhostTowerClearanceLift + GhostTowerClearance.Z), FQuat::Identity,
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(GhostTowerClearance), Query))
        {
            return;    // overlapping a wall
        }
        Spots.Add({ Location, Location.Z - Aim.Z + Offset.Size2D() });
    };
    TrySpot(FVector::ZeroVector);
    if (Spots.IsEmpty() || Spots[0].Cost > 0.0)
    {
        for (int32 Ring = 1; Ring <= 3; ++Ring)
        {
            for (int32 Step = 0; Step < 8; ++Step)
            {
                TrySpot(FRotator(0.0, Step * 45.0, 0.0).Vector() * (MaxNudge * Ring / 3.f));
            }
        }
        Spots.StableSort([](const FSpot& A, const FSpot& B) { return A.Cost < B.Cost; });
    }
    for (const FSpot& Spot : Spots)
    {
        if (HasFighterRoom(Spot.Location))
        {
            OutAnchor = Spot.Location;
            return true;
        }
    }
    return false;
}

bool AVTGhostPawn::HasFighterRoom(const FVector& Anchor) const
{
    // Somewhere right next to the tower a fighter must fit and hit the bottom item, standing beside it
    // or jumping up from the ground below. A gap too narrow for the body is no tower spot.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostFighterRoom), false, this);
    const FCollisionShape Body = FCollisionShape::MakeCapsule(FighterRadius, FighterHalfHeight);
    const float Near = GhostTowerClearance.X + FighterRadius + 8.f;
    for (const float Reach : { Near, Near + 30.f })
    {
        for (int32 Step = 0; Step < 8; ++Step)
        {
            const FVector Spot = Anchor + FRotator(0.0, Step * 45.0, 0.0).Vector() * Reach;
            // The body drops from just above the tower base, so the whole way it has to jump is clear.
            // Under a low roof it starts lower.
            FHitResult Ground;
            bool bStands = false;
            for (const float Lift : { 40.f, -40.f })
            {
                bStands = GetWorld()->SweepSingleByObjectType(Ground,
                    Spot + FVector::UpVector * (FighterHalfHeight + Lift),
                    Spot + FVector::UpVector * (FighterHalfHeight - JumpAttackDrop),
                    FQuat::Identity, SolidObjects(), Body, Query)
                    && !Ground.bStartPenetrating && Ground.ImpactNormal.Z >= WalkableNormalZ;
                if (bStands) break;
            }
            if (!bStands) continue;

            // no wall between the fighter and the bottom item
            FHitResult Wall;
            const FVector Item = Anchor + FVector::UpVector * 35.f;
            if (GetWorld()->LineTraceSingleByChannel(Wall, FVector(Spot.X, Spot.Y, Item.Z), Item, ECC_Visibility, Query)) continue;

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
    return TraceFloor(Sample + Probe, Sample - Probe, Hit) && ResolveAnchor(Hit, ValidatedLocation)
        && CanPlaceFrom(ValidatedLocation);
}

void AVTGhostPawn::ConfirmAnchor()
{
    if (!IsExploring())
    {
        return;
    }
    FHitResult Hit;
    FVector Anchor;
    if (TraceAimedSurface(Hit) && ResolveAnchor(Hit, Anchor) && CanPlaceFrom(Anchor))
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

bool AVTGhostPawn::CanTowerStandAt(const FVector& Floor, FVector& OutAnchor) const
{
    FHitResult Hit;
    return TraceFloor(Floor + FVector::UpVector * 30.0, Floor - FVector::UpVector * 60.0, Hit) && ResolveAnchor(Hit, OutAnchor);
}

bool AVTGhostPawn::PickAnchor(const FVector& Floor)
{
    FHitResult Hit;
    FVector Anchor;
    if (!TraceFloor(Floor + FVector::UpVector * 30.0, Floor - FVector::UpVector * 60.0, Hit) || !ValidateAnchor(Hit.ImpactPoint, Anchor))
    {
        return false;
    }
    ConfirmedAnchor = Anchor;
    return true;
}

FVector AVTGhostPawn::GetTowerAnchor_Implementation() const
{
    if (ConfirmedAnchor.IsSet())
    {
        return ConfirmedAnchor.GetValue();
    }
    return AnchorCandidate.Get(FeetLocation);
}
