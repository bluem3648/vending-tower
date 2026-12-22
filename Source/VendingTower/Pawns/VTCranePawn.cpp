#include "VTCranePawn.h"
#include "../AI/VTBotController.h"

#include "../Items/VTItemRules.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "../VTAudio.h"
#include "../VTPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName CraneBuildableTag(TEXT("Buildable"));

    bool CanHideCraneOccluder(const AActor* Actor, const AVTTower* Tower, const AActor* Floor = nullptr)
    {
        if (!IsValid(Actor) || Actor->IsHidden() || Actor == Tower || Actor->GetOwner() == Tower || Actor == Floor)
        {
            return false;
        }
        if (Actor->ActorHasTag(CraneBuildableTag))
        {
            // Flat buildable ground stays. Buildings and containers are buildable on their roofs (double jump)
            // but their walls still block the camera, so those can be cleared.
            const FVector Extent = Actor->GetComponentsBoundingBox(true).GetExtent();
            return Extent.Z > FMath::Min(Extent.X, Extent.Y) * 0.3;
        }
        return true;
    }

    FName GetArenaProxySurface(const UMeshComponent& Proxy)
    {
        const UMaterialInterface* Material = Proxy.GetMaterial(0);
        if (!Material)
        {
            return NAME_None;
        }

        // Arena generation gives hidden proxy cubes and merged surfaces the same color suffix.
        FString Color = Material->GetName();
        if (!Color.RemoveFromStart(TEXT("MI_VT_Blockout_")))
        {
            return NAME_None;
        }

        Color.ReplaceInline(TEXT("_"), TEXT(""));
        return FName(*(TEXT("SM_VT_Arena_") + Color));
    }

    bool IsArenaGroundSurface(FName Asset)
    {
        static const TSet<FName> GroundSurfaces{
            TEXT("SM_VT_Arena_Asphalt"), TEXT("SM_VT_Arena_Dirt"), TEXT("SM_VT_Arena_Grass"),
            TEXT("SM_VT_Arena_GrassHill"), TEXT("SM_VT_Arena_Road"), TEXT("SM_VT_Arena_Sand"),
            TEXT("SM_VT_Arena_Terrace"), TEXT("SM_VT_Arena_Tile")
        };
        return GroundSurfaces.Contains(Asset);
    }
}

AVTCranePawn::AVTCranePawn()
{
    bReplicates = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("CraneRoot"));
    CraneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CraneMesh"));
    CraneMesh->SetupAttachment(RootComponent);
    CraneMesh->SetCollisionProfileName(TEXT("NoCollision"));
    CraneMesh->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
    CraneMesh->SetRelativeScale3D(FVector(0.25, 2.0, 0.15));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> BoxMesh(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder"));
    BoxPreviewMesh = BoxMesh.Object;
    CylinderPreviewMesh = CylinderMesh.Object;
    CraneMesh->SetStaticMesh(BoxPreviewMesh);
    // 아트 크레인 (피벗 = 갈고리 끝). 있으면 기본 상자 대신 쓰고, 매달린 아이템 바로 위를 따라다닌다
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ArtCrane(TEXT("/Game/VendingTower/Crane/Art/SM_VT_Crane.SM_VT_Crane"));
    if (ArtCrane.Succeeded())
    {
        CraneMesh->SetStaticMesh(ArtCrane.Object);
        CraneMesh->SetRelativeScale3D(FVector::OneVector);
        bArtCrane = true;
    }

    HangingItem = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HangingItem"));
    HangingItem->SetupAttachment(RootComponent);
    HangingItem->SetCollisionProfileName(TEXT("NoCollision"));
    HangingItem->SetVisibility(false);

    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(RootComponent);
    SpringArm->SetRelativeLocation(FVector(0.0, 0.0, -130.0));
    SpringArm->SetRelativeRotation(FRotator(-22.0, 0.0, 0.0));
    SpringArm->TargetArmLength = 650.f;
    SpringArm->bDoCollisionTest = false;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
}

void AVTCranePawn::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Tower();
    if (HasAuthority() && !bCanDrop)
    {
        Reload();
    }
}

void AVTCranePawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(ReloadTimer);
    Super::EndPlay(EndPlayReason);
}

void AVTCranePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    if (Input && PC && PC->DropAction)
    {
        Input->BindAction(PC->DropAction, ETriggerEvent::Started, this, &AVTCranePawn::Drop);
    }
}

void AVTCranePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTCranePawn, Tower);
    DOREPLIFETIME(AVTCranePawn, NextItemKind);
    DOREPLIFETIME(AVTCranePawn, bCanDrop);
}

void AVTCranePawn::SetTower(AVTTower* NewTower)
{
    if (!HasAuthority() || Tower == NewTower)
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(ReloadTimer);
    Tower = NewTower;
    bCanDrop = false;
    OnRep_Tower();
    if (HasActorBegunPlay())
    {
        Reload();
    }
    ForceNetUpdate();
}

bool AVTCranePawn::HasOwnedTower() const
{
    const AController* PC = GetController();
    return VTMatch::IsPlayer(PC) && PC->GetPawn() == this && IsValid(Tower) && Tower->GetOwner() == PC;
}

bool AVTCranePawn::IsStacking() const
{
    const AController* PC = GetController();
    return VTMatch::IsPlayer(PC) && PC->GetPawn() == this && VTMatch::GetPhase(PC) == EVTMatchPhase::Stack;
}

void AVTCranePawn::AppendDropOccluders(const FVector& ViewLocation,
    TSet<FPrimitiveComponentId>& HiddenComponents)
{
    if (!HasOwnedTower())
    {
        return;
    }

    // Arena art includes static mesh actors with collision disabled. Cache candidates across views.
    UWorld* World = GetWorld();
    const double Now = World->GetRealTimeSeconds();
    if (Now >= NextOccluderScanTime)
    {
        NextOccluderScanTime = Now + 0.5;
        CollisionlessMeshes.Reset();
        for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
        {
            UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
            if (Mesh && !Mesh->IsQueryCollisionEnabled())
            {
                CollisionlessMeshes.Add(Mesh);
            }
        }
    }

    // Match AddItem's world-Y swing and landing height. During reload, keep the support visible.
    const FVector TowerLocation = Tower->GetActorLocation();
    const AVTStackItem* TopItem = Tower->GetTopItem();
    const double SupportY = IsValid(TopItem) ? TopItem->GetActorLocation().Y : TowerLocation.Y;
    const double TopZ = Tower->GetTopZ();
    const FVector Support(TowerLocation.X, SupportY, TopZ);
    const FVector Aim(TowerLocation.X, TowerLocation.Y + SwingOffset, TopZ);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(CraneDropOcclusion), true, this);
    Params.AddIgnoredActor(Tower);

    // whatever the tower stands on (ground, a roof) is never cleared
    const AActor* Floor = nullptr;
    {
        FHitResult Below;
        if (World->LineTraceSingleByChannel(Below, TowerLocation + FVector(0, 0, 30), TowerLocation - FVector(0, 0, 300), ECC_Visibility, Params))
        {
            Floor = Below.GetActor();
        }
    }
    // a fat sweep rather than a thin line, so things that only cover part of the tower or the crane are cleared too
    constexpr float ClearRadius = 45.f;
    const auto TraceTo = [&](const FVector& Target)
    {
        TArray<FHitResult> Hits;
        World->SweepMultiByObjectType(Hits, ViewLocation, Target, FQuat::Identity, FCollisionObjectQueryParams::AllObjects,
            FCollisionShape::MakeSphere(ClearRadius), Params);
        TSet<FName> ArenaSurfaces;
        for (const FHitResult& Hit : Hits)
        {
            const AActor* Blocker = Hit.GetActor();
            if (!CanHideCraneOccluder(Blocker, Tower, Floor))
            {
                continue;
            }

            if (const UMeshComponent* Mesh = Cast<UMeshComponent>(Hit.GetComponent()))
            {
                if (Mesh->IsRegistered() && Mesh->IsVisible())
                {
                    HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
                }
                else if (const FName Surface = GetArenaProxySurface(*Mesh); !Surface.IsNone())
                {
                    ArenaSurfaces.Add(Surface);
                }
                continue;
            }

            // A box or capsule can provide collision for an otherwise collisionless mesh.
            TInlineComponentArray<UMeshComponent*> Meshes;
            Blocker->GetComponents(Meshes);
            for (const UMeshComponent* Mesh : Meshes)
            {
                if (Mesh->IsRegistered() && Mesh->IsVisible()
                    && FMath::LineBoxIntersection(Mesh->Bounds.GetBox().ExpandBy(ClearRadius), ViewLocation, Target, Target - ViewLocation))
                {
                    HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
                }
            }
        }

        for (const TWeakObjectPtr<UStaticMeshComponent>& Candidate : CollisionlessMeshes)
        {
            const UStaticMeshComponent* Mesh = Candidate.Get();
            if (!Mesh || !Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->IsQueryCollisionEnabled()
                || !CanHideCraneOccluder(Mesh->GetOwner(), Tower, Floor) || !Mesh->GetStaticMesh())
            {
                continue;
            }

            const FName Asset = Mesh->GetStaticMesh()->GetFName();
            const bool bMergedArenaSurface = Asset.ToString().StartsWith(TEXT("SM_VT_Arena_"));
            // Merged arena art has map-sized bounds. Require an actual hit on a proxy of its kind.
            if (bMergedArenaSurface && (!ArenaSurfaces.Contains(Asset) || IsArenaGroundSurface(Asset)))
            {
                continue;
            }

            const FBox Bounds = Mesh->Bounds.GetBox();
            const FVector Extent = Bounds.GetExtent();
            if ((bMergedArenaSurface || Extent.Z > FMath::Min(Extent.X, Extent.Y) * 0.1)
                && FMath::LineBoxIntersection(bMergedArenaSurface ? Bounds : Bounds.ExpandBy(ClearRadius), ViewLocation, Target, Target - ViewLocation))
            {
                HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
            }
        }
    };

    TraceTo(Support);
    if (bCanDrop && !Aim.Equals(Support))
    {
        TraceTo(Aim);
    }
    // the bottom of the tower and the can hanging from the crane must show as well
    TraceTo(TowerLocation + FVector(0.0, 0.0, ClearRadius + 10.0));
    if (HangingItem && HangingItem->IsVisible())
    {
        TraceTo(HangingItem->GetComponentLocation());
    }
}

void AVTCranePawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // Deferred spawn may finish before the controller possesses this pawn.
    if (HasAuthority() && !bCanDrop && !GetWorldTimerManager().IsTimerActive(ReloadTimer))
    {
        Reload();
    }
    UpdateCranePosition();
    UpdatePreviewVisibility();

    const AGameStateBase* GameState = GetWorld()->GetGameState();
    const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const double Period = FMath::Max(0.01, static_cast<double>(SwingPeriod));
    SwingOffset = FMath::Max(0.f, SwingAmplitude) * FMath::Sin(2.0 * PI * FMath::Fmod(Now, Period) / Period);
    HangingItem->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset));
    UpdateHookPosition();
}

void AVTCranePawn::UpdateHookPosition()
{
    if (!bArtCrane)
    {
        return;
    }
    // 메시 아이템은 피벗이 바닥, 기본 도형은 가운데라 꼭대기 높이를 바운드로 구한다
    float Top = 60.f;
    if (const UStaticMesh* Visual = HangingItem->GetStaticMesh())
    {
        const FBoxSphereBounds B = Visual->GetBounds();
        Top = (B.Origin.Z + B.BoxExtent.Z) * HangingItem->GetRelativeScale3D().Z;
    }
    CraneMesh->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset + Top + 2.0));
}

void AVTCranePawn::UpdateCranePosition()
{
    if (IsValid(Tower))
    {
        FVector Position = Tower->GetActorLocation();
        Position.Z = Tower->GetTopZ() + CraneClearance;
        SetActorLocationAndRotation(Position, FRotator::ZeroRotator);
    }
}

void AVTCranePawn::OnRep_Tower()
{
    UpdateCranePosition();
    OnRep_NextItemKind();
    UpdatePreviewVisibility();
}

void AVTCranePawn::UpdatePreviewVisibility()
{
    const bool bHasTower = IsValid(Tower);
    CraneMesh->SetVisibility(bHasTower);
    HangingItem->SetVisibility(bHasTower && bCanDrop);
}

void AVTCranePawn::OnRep_NextItemKind()
{
    FVTItemType Preview;
    if (!IsValid(Tower) || !Tower->GetItemType(NextItemKind, Preview)) return;
    if (UStaticMesh* Visual = Preview.Mesh.LoadSynchronous())
    {
        HangingItem->SetStaticMesh(Visual);
        HangingItem->SetRelativeScale3D(FVector(VTItemRules::ItemScale));
        PreviewHeightOffset = 0.f;
    }
    else
    {
        const FVector2D Size(Preview.Width, Preview.Height);
        HangingItem->SetStaticMesh(NextItemKind == EVTItemKind::Snack ? BoxPreviewMesh : CylinderPreviewMesh);
        HangingItem->SetRelativeScale3D(FVector(Size.X / 100.0, Size.X / 100.0, Size.Y / 100.0));
        PreviewHeightOffset = Size.Y * 0.5;
    }
    HangingItem->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset));
}

void AVTCranePawn::OnRep_CanDrop()
{
    if (bCanDrop && !bWasCanDrop && IsStacking() && GetNetMode() != NM_DedicatedServer)
    {
        if (VTMatch::IsLocalHuman(this))
        {
            VTAudio::Play2D(this, TEXT("SFX_VT_VendingDispense"), 0.80f, FMath::FRandRange(0.95f, 1.05f));
        }
        else
        {
            VTAudio::PlayAt(this, TEXT("SFX_VT_VendingDispense"), GetActorLocation(), 0.70f, FMath::FRandRange(0.95f, 1.05f));
        }
    }
    bWasCanDrop = bCanDrop;
    UpdatePreviewVisibility();
}

bool AVTCranePawn::CanDropNow() const
{
    return bCanDrop && IsStacking() && IsValid(Tower);
}

float AVTCranePawn::GetSupportOffset() const
{
    const AVTStackItem* Top = IsValid(Tower) ? Tower->GetTopItem() : nullptr;
    return Top ? static_cast<float>(Top->GetActorLocation().Y - Tower->GetActorLocation().Y) : 0.f;
}

void AVTCranePawn::Drop()
{
    if (CanDropNow())
    {
        if (VTMatch::IsLocalHuman(this)) VTAudio::Play2D(this, TEXT("SFX_VT_CraneDrop"), 0.82f, FMath::FRandRange(0.96f, 1.06f));
        Server_Drop(SwingOffset);
    }
}

void AVTCranePawn::Server_Drop_Implementation(float Offset)
{
    if (!HasAuthority() || !IsStacking() || !HasOwnedTower() || !bCanDrop || !FMath::IsFinite(Offset))
    {
        return;
    }

    const float Amplitude = FMath::Max(0.f, SwingAmplitude);
    const float DropOffset = FMath::Clamp(Offset, -Amplitude, Amplitude);
    const float DropFromZ = Tower->GetTopZ() + CraneClearance;
    bCanDrop = false;
    OnRep_CanDrop();
    GetWorldTimerManager().SetTimer(ReloadTimer, this, &AVTCranePawn::Reload, FMath::Max(0.01f, ReloadDelay), false);
    ForceNetUpdate();

    Tower->AddItem(NextItemKind, DropOffset, DropFromZ);
}

void AVTCranePawn::Reload()
{
    if (!HasAuthority() || !HasOwnedTower())
    {
        return;
    }

    NextItemKind = Tower->RollNextItemKind();
    bCanDrop = true;
    OnRep_NextItemKind();
    OnRep_CanDrop();
    ForceNetUpdate();
}
