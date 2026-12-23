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
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // The plate may sink into walls and slopes, as long as this much of it still shows.
    constexpr float PlateRadius = 50.f;
    constexpr float MinPlateShowing = 0.7f;
    constexpr float PlateProbeLift = 6.f;    // just above the floor's unevenness
    // The stack itself needs this column free above the plate.
    const FVector StackColumn(14.f, 14.f, 92.f);
    constexpr float StackColumnLift = 15.f;
    const FName ExploreBoundsTag(TEXT("VTExploreBounds"));
    const FName PreviewColorParameter(TEXT("Color"));
    constexpr double PreviewInterval = 0.1;
    constexpr double CandidateInterval = 0.2;
    constexpr float SettleHeight = 25.f;    // the floating plate drops onto a surface this close below it
    constexpr float HoldDepth = 15.f;       // a surface this close under the plate holds it

    // The tower base may rest on bumps up to this high above the point aimed at.
    constexpr float MaxBump = 60.f;
    // It may also slide this far off the point aimed at. Less than the plate's radius,
    // so it still rests on that point, even if the other side hangs in the air.
    constexpr float MaxNudge = 45.f;

    // Fighter body and moves, from AVTVendingCharacter: capsule 50 x 90, double jump 2.9m.
    constexpr float FighterRadius = 52.f;
    constexpr float FighterHalfHeight = 90.f;
    // A jumping fighter still hits the bottom item from ground this far below the tower.
    constexpr float JumpAttackDrop = 330.f;
    constexpr float JumpReach = 280.f;    // onto a ledge this high above the feet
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
    AnchorPreview->SetRelativeScale3D(FVector(1.0, 1.0, 0.1));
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

    ConfirmedMark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ConfirmedMark"));
    ConfirmedMark->SetupAttachment(GetRootComponent());
    ConfirmedMark->SetAbsolute(true, true, true);
    ConfirmedMark->SetRelativeScale3D(FVector(1.0, 1.0, 0.1));
    ConfirmedMark->SetCollisionProfileName(TEXT("NoCollision"));
    ConfirmedMark->SetVisibility(false);
    ConfirmedMark->SetTranslucentSortPriority(1);
    ConfirmedMark->SetStaticMesh(DiskMesh.Object);
    ConfirmedMark->SetMaterial(0, TranslucentMaterial.Object);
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

void AVTGhostPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTGhostPawn, bSpectating);
}

void AVTGhostPawn::BecomeSpectator()
{
    bSpectating = true;
    ApplySpectatorCollision();
    ForceNetUpdate();
}

void AVTGhostPawn::ApplySpectatorCollision()
{
    if (!bSpectating) return;
    // Only the world holds it up. Towers, thrown items and hooks pass through it, so nobody in the fight can feel it.
    UCapsuleComponent* Capsule = GetCapsuleComponent();
    for (const ECollisionChannel Channel : { ECC_WorldDynamic, ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible, ECC_Visibility })
    {
        Capsule->SetCollisionResponseToChannel(Channel, ECR_Ignore);
    }
    GetCharacterMovement()->bEnablePhysicsInteraction = false;
    AnchorPreview->SetVisibility(false);
    ConfirmedMark->SetVisibility(false);
}

bool AVTGhostPawn::IsExploring() const
{
    const AController* PC = GetController();
    return !bSpectating && VTMatch::IsPlayer(PC) && PC->GetPawn() == this && VTMatch::GetPhase(PC) == EVTMatchPhase::Explore;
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

    // The plate floats along with the aim every frame; whether it can stand there is checked less often.
    const FVector Plate = GetAimedPlate();
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= NextPreviewTime)
    {
        NextPreviewTime = Now + PreviewInterval;
        FVector Anchor;
        bPreviewBuildable = ResolvePlate(Plate, Anchor) && CanPlaceFrom(Anchor);
        PreviewSettle = bPreviewBuildable ? Anchor - Plate : FVector::ZeroVector;
        if (!PreviewMaterial)
        {
            PreviewMaterial = AnchorPreview->CreateDynamicMaterialInstance(0);
        }
        if (PreviewMaterial)
        {
            PreviewMaterial->SetVectorParameterValue(PreviewColorParameter,
                bPreviewBuildable ? FLinearColor(0.f, 0.45f, 0.03f, 0.98f) : FLinearColor(1.f, 0.02f, 0.02f, 0.98f));
        }
        if (bPreviewBuildable && Now >= NextCandidateTime)
        {
            NextCandidateTime = Now + CandidateInterval;
            Server_SetAnchorCandidate(FVector_NetQuantize10(Plate));
        }
    }
    AnchorPreview->SetWorldLocationAndRotation(Plate + PreviewSettle + FVector::UpVector * 5.5, FRotator::ZeroRotator);
    AnchorPreview->SetVisibility(true);
}

bool AVTGhostPawn::TraceFloor(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(VTGhostFloor), false, this);
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
}

FVector AVTGhostPawn::GetAimedPlate() const
{
    const FVector Body = GetActorLocation();
    const APlayerController* PC = Cast<APlayerController>(GetController());
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Body;
    const FVector Aim = (GetAimPoint() - Eye).GetSafeNormal();
    // along the crosshair, measured from the body and not from the camera behind it
    const FVector Start = Eye + Aim * FMath::Max(0.0, FVector::DotProduct(Body - Eye, Aim));
    const FVector End = Start + Aim * PlateDistance;
    FHitResult Hit;
    if (!TraceFloor(Start, End, Hit) || Hit.bStartPenetrating) return End;
    if (Hit.ImpactNormal.Z >= MinFloorNormalZ) return Hit.ImpactPoint;
    // in front of a wall, not in it
    return Hit.ImpactPoint + Hit.ImpactNormal.GetSafeNormal2D() * 20.0;
}

bool AVTGhostPawn::CanPlaceFrom(const FVector& Anchor) const
{
    // close by, and no higher than a jump attack reaches from where the explorer last stood,
    // or from a ledge beside the tower that the explorer could jump onto (a roof above an awning).
    // The slack covers sliding off walls and the lag between the player's machine and the server.
    constexpr double Slack = 100.0;
    return FVector::Dist2D(Anchor, GetActorLocation()) <= PlaceRange + Slack
        && (Anchor.Z <= FeetLocation.Z + JumpAttackDrop + 5.0 || HasFighterRoom(Anchor, FeetLocation.Z + JumpReach));
}

bool AVTGhostPawn::ResolveAnchor(const FHitResult& Hit, FVector& OutAnchor) const
{
    if (Hit.bStartPenetrating || !IsValid(Hit.GetActor())
        || Hit.ImpactNormal.Z < MinFloorNormalZ
        || !ExploreBounds.IsInsideOrOn(Hit.ImpactPoint))
    {
        return false;
    }
    return ResolvePlate(Hit.ImpactPoint, OutAnchor);
}

bool AVTGhostPawn::ResolvePlate(const FVector& Plate, FVector& OutAnchor) const
{
    // Just above a surface: settle on it. Higher up it stays floating, and nothing holds it.
    FVector Aimed = Plate;
    FHitResult Under;
    if (TraceFloor(Plate + FVector::UpVector * 5.0, Plate - FVector::UpVector * SettleHeight, Under)
        && !Under.bStartPenetrating && Under.ImpactNormal.Z >= MinFloorNormalZ)
    {
        Aimed.Z = Under.ImpactPoint.Z;
    }

    // Try the point aimed at first, then lift the plate out of a slope or a bump and slide it off a wall.
    // The spot with the smallest lift and slide wins.
    struct FSpot { FVector Offset; double Cost; };
    static const TArray<FSpot> Spots = []
    {
        TArray<FSpot> Result;
        for (int32 Lift = 0; Lift <= 4; ++Lift)
        {
            const double Up = MaxBump * Lift / 4.0;
            Result.Add({ FVector(0.0, 0.0, Up), Up });
            for (int32 Ring = 1; Ring <= 3; ++Ring)
            {
                const double Out = MaxNudge * Ring / 3.0;
                for (int32 Step = 0; Step < 8; ++Step)
                {
                    Result.Add({ FRotator(0.0, Step * 45.0, 0.0).Vector() * Out + FVector(0.0, 0.0, Up), Up + Out });
                }
            }
        }
        Result.StableSort([](const FSpot& A, const FSpot& B) { return A.Cost < B.Cost; });
        return Result;
    }();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostClearance), false, this);
    TArray<FVector2D, TInlineAllocator<8>> NoRoom;
    for (const FSpot& Spot : Spots)
    {
        if (NoRoom.Contains(FVector2D(Spot.Offset))) continue;
        const FVector Location = Aimed + Spot.Offset;
        if (!ExploreBounds.IsInsideOrOn(Location)
            || GetWorld()->OverlapAnyTestByObjectType(Location + FVector::UpVector * (StackColumnLift + StackColumn.Z), FQuat::Identity,
                SolidObjects(), FCollisionShape::MakeBox(StackColumn), Query))
        {
            continue;
        }
        // not through a thin wall to its other side
        const FVector Up = FVector::UpVector * PlateProbeLift;
        if (!Spot.Offset.IsNearlyZero() && GetWorld()->LineTraceTestByObjectType(
            FVector(Aimed.X, Aimed.Y, Location.Z) + Up, Location + Up, SolidObjects(), Query))
        {
            continue;
        }
        TArray<float> Reach;
        MeasurePlate(Location, 16, Reach);
        float Showing = 0.f;
        for (const float Length : Reach) Showing += FMath::Square(Length / PlateRadius) / Reach.Num();
        if (Showing >= MinPlateShowing && IsPlateHeld(Location, Reach))
        {
            // The room beside the tower hardly changes with a small lift or slide, and is slow to check: a few tries do.
            if (HasFighterRoom(Location))
            {
                OutAnchor = Location;
                return true;
            }
            if (NoRoom.Num() >= 5) return false;
            NoRoom.Add(FVector2D(Spot.Offset));
        }
    }
    return false;
}

bool AVTGhostPawn::IsPlateHeld(const FVector& Anchor, const TArray<float>& Reach) const
{
    // Something under the middle or under any side is enough. A bare wall next to it does not hold it.
    for (int32 Step = -1; Step < Reach.Num(); ++Step)
    {
        const FVector Side = Step < 0 ? FVector::ZeroVector
            : FRotator(0.0, Step * 360.0 / Reach.Num(), 0.0).Vector() * FMath::Clamp(Reach[Step] - 3.0, 0.0, PlateRadius - 5.0);
        FHitResult Below;
        if (TraceFloor(Anchor + Side + FVector::UpVector * PlateProbeLift, Anchor + Side - FVector::UpVector * HoldDepth, Below)
            && !Below.bStartPenetrating && Below.ImpactNormal.Z >= MinFloorNormalZ)
        {
            return true;
        }
    }
    return false;
}

void AVTGhostPawn::MeasurePlate(const FVector& Anchor, int32 Directions, TArray<float>& OutReach) const
{
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostPlate), false, this);
    const FVector Centre = Anchor + FVector::UpVector * PlateProbeLift;
    OutReach.Reset(Directions);
    for (int32 Step = 0; Step < Directions; ++Step)
    {
        FHitResult Wall;
        const FVector Rim = Centre + FRotator(0.0, Step * 360.0 / Directions, 0.0).Vector() * PlateRadius;
        const bool bWall = GetWorld()->LineTraceSingleByObjectType(Wall, Centre, Rim, SolidObjects(), Query);
        OutReach.Add(bWall ? Wall.Distance : PlateRadius);
    }
}

float AVTGhostPawn::FindStackYaw(const FVector& Anchor) const
{
    // Without walls around, keep looking the way the explorer did.
    const FVector Toward = Anchor - ConfirmedFrom.Get(GetActorLocation());
    const float Facing = Toward.SizeSquared2D() > FMath::Square(30.0) ? Toward.Rotation().Yaw : GetActorRotation().Yaw;

    constexpr int32 Rays = 72;
    TArray<float> Reach;
    MeasurePlate(Anchor, Rays, Reach);
    const auto Shows = [&Reach](const FVector2D& Point)
    {
        const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Point.Y, Point.X));
        return Point.Size() <= Reach[(FMath::RoundToInt32(Angle * Rays / 360.0) + Rays) % Rays] + 0.01;
    };

    // the longest unbroken line across the showing part of the plate, for every direction
    constexpr int32 Lines = 36;
    constexpr double Grain = 2.5;
    TArray<double> Longest;
    FVector2D Middle = FVector2D::ZeroVector;    // of the showing part
    for (int32 Line = 0; Line < Lines; ++Line)
    {
        const FVector2D Along(FMath::Cos(PI * Line / Lines), FMath::Sin(PI * Line / Lines));
        const FVector2D Across(-Along.Y, Along.X);
        double Best = 0.0;
        for (double Side = -PlateRadius; Side <= PlateRadius; Side += Grain)
        {
            double Run = 0.0;
            for (double At = -PlateRadius; At <= PlateRadius; At += Grain)
            {
                const FVector2D Point = Along * At + Across * Side;
                const bool bShows = Shows(Point);
                Run = bShows ? Run + Grain : 0.0;
                Best = FMath::Max(Best, Run);
                if (bShows && Line == 0) Middle += Point;
            }
        }
        Longest.Add(Best);
    }

    // Lines about as long as the longest one next to each other: take the middle one. Along a wall that is the parallel.
    const int32 Top = Longest.Find(FMath::Max(Longest));
    const auto IsLong = [&](int32 Line) { return Longest[(Line + Lines) % Lines] >= Longest[Top] - Grain * 1.5; };
    int32 First = Top, Last = Top;
    while (Last - First < Lines - 1 && IsLong(First - 1)) --First;
    while (Last - First < Lines - 1 && IsLong(Last + 1)) ++Last;
    if (Last - First >= Lines * 0.8) return Facing;

    // look across it, from the side where more of the plate shows
    const double LineYaw = 180.0 * (First + Last) * 0.5 / Lines;
    const FVector2D Look(FMath::Cos(FMath::DegreesToRadians(LineYaw + 90.0)), FMath::Sin(FMath::DegreesToRadians(LineYaw + 90.0)));
    const double Open = FVector2D::DotProduct(Middle.GetSafeNormal(), Look);
    const double Prefer = FMath::Abs(Open) > 0.2 ? -Open : FVector2D::DotProduct(FVector2D(FRotator(0.0, Facing, 0.0).Vector()), Look);
    return FRotator::NormalizeAxis(LineYaw + (Prefer >= 0.0 ? 90.0 : -90.0));
}

bool AVTGhostPawn::HasFighterRoom(const FVector& Anchor, double MaxFeetZ) const
{
    // Somewhere right next to the tower a fighter must fit and hit the bottom item, standing beside it
    // or jumping up from the ground below. A gap too narrow for the body is no tower spot.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTGhostFighterRoom), false, this);
    const FCollisionShape Body = FCollisionShape::MakeCapsule(FighterRadius, FighterHalfHeight);
    for (const float Reach : { 105.f, 80.f, 135.f })
    {
        for (int32 Step = 0; Step < 16; ++Step)
        {
            const FVector Spot = Anchor + FRotator(0.0, Step * 22.5, 0.0).Vector() * Reach;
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
            if (!bStands || Ground.Location.Z - FighterHalfHeight > MaxFeetZ) continue;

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

    return ResolvePlate(ExploreBounds.GetClosestPointTo(Location), ValidatedLocation) && CanPlaceFrom(ValidatedLocation);
}

void AVTGhostPawn::ConfirmAnchor()
{
    if (!IsExploring())
    {
        return;
    }
    FVector Anchor;
    const FVector Plate = GetAimedPlate();
    if (ResolvePlate(Plate, Anchor) && CanPlaceFrom(Anchor))
    {
        VTAudio::Play2D(this, TEXT("SFX_VT_AnchorConfirm"), 0.85f);
        Server_ConfirmAnchor(FVector_NetQuantize10(Plate));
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
        ConfirmedFrom = GetActorLocation();
        Client_ShowConfirmed(ValidatedLocation);
    }
}

void AVTGhostPawn::Client_ShowConfirmed_Implementation(FVector_NetQuantize10 Anchor)
{
    if (!ConfirmedMark->IsVisible())
    {
        // blue: chosen. Green and red only tell whether a tower can stand under the crosshair
        if (UMaterialInstanceDynamic* Look = ConfirmedMark->CreateDynamicMaterialInstance(0))
        {
            Look->SetVectorParameterValue(PreviewColorParameter, FLinearColor(0.f, 0.08f, 1.f, 0.85f));
        }
    }
    ConfirmedMark->SetWorldLocationAndRotation(Anchor + FVector::UpVector * 5.0, FRotator::ZeroRotator);
    ConfirmedMark->SetVisibility(true);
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
    ConfirmedFrom = GetActorLocation();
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
