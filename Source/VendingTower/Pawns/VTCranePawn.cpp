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
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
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
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WorldGround(TEXT("/Game/VendingTower/Maps/Art/M_VT_WorldGround.M_VT_WorldGround"));
    GroundFillMaterial = WorldGround.Object;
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

    // Everything that shows in front of the tower goes, whether or not it covers the tower right now.
    // Only what is lower than the tower's foot (the ground) and what stands behind the tower stays.
    UWorld* World = GetWorld();
    const FVector Foot = Tower->GetActorLocation();
    constexpr double SideReach = 750.0;   // half the view's width at the tower
    // seen from the tower: X away from the camera, Y along the swing
    const FTransform ToTower = FTransform(Tower->GetActorRotation(), Foot).Inverse();
    const FBox Front(FVector(FMath::Min(ToTower.TransformPosition(ViewLocation).X, 0.0) - 50.0, -SideReach, 10.0),
        FVector(30.0, SideReach, 100000.0));

    FCollisionQueryParams Params(SCENE_QUERY_STAT(CraneDropOcclusion), true, this);
    Params.AddIgnoredActor(Tower);
    FHitResult Below;
    World->LineTraceSingleByChannel(Below, Foot + FVector(0, 0, 30), Foot - FVector(0, 0, 300), ECC_Visibility, Params);
    const AActor* Floor = Below.GetActor();
    const UMeshComponent* FloorMesh = Cast<UMeshComponent>(Below.GetComponent());
    const FName FloorSurface = FloorMesh && !FloorMesh->IsVisible() ? GetArenaProxySurface(*FloorMesh) : NAME_None;

    // What the tower stands on stays, unless it covers the tower itself (standing inside a container or a stall).
    const auto CoversTower = [&](UPrimitiveComponent* Prim)
    {
        for (const double Side : { -50.0, 0.0, 50.0 })
        {
            FHitResult Hit;
            if (Prim->LineTraceComponent(Hit, ViewLocation, Foot + Tower->GetActorRightVector() * Side + FVector(0.0, 0.0, 25.0), Params)) return true;
        }
        return false;
    };

    TArray<const UMeshComponent*> MergedArt;
    TSet<FName> HiddenSurfaces;
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        AActor* Actor = *It;
        if (Actor == this || Actor == Tower || Actor->GetOwner() == Tower) continue;
        TInlineComponentArray<UMeshComponent*> Meshes(Actor);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (!Mesh->IsRegistered()) continue;
            const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Mesh);
            const bool bShown = Mesh->IsVisible() && !Actor->IsHidden();
            if (bShown && Static && Static->GetStaticMesh() && Static->GetStaticMesh()->GetName().StartsWith(TEXT("SM_VT_Arena_")))
            {
                // Merged arena art has map-sized bounds; its hidden proxies say where it really is.
                MergedArt.Add(Mesh);
                continue;
            }
            if (!Front.Intersect(Mesh->CalcBounds(Mesh->GetComponentTransform() * ToTower).GetBox())) continue;
            if (bShown)
            {
                if (Actor != Floor || CoversTower(Mesh)) HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
            }
            else if (Mesh->IsQueryCollisionEnabled())
            {
                const FName Surface = GetArenaProxySurface(*Mesh);
                if (!Surface.IsNone() && (Surface != FloorSurface || CoversTower(Mesh))) HiddenSurfaces.Add(Surface);
            }
        }
    }
    for (const UMeshComponent* Mesh : MergedArt)
    {
        if (HiddenSurfaces.Contains(CastChecked<UStaticMeshComponent>(Mesh)->GetStaticMesh()->GetFName()))
        {
            HiddenComponents.Add(Mesh->GetPrimitiveSceneId());
        }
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
    if (!bGroundFilled && IsStacking() && HasOwnedTower() && VTMatch::IsLocalHuman(this) && GetNetMode() != NM_DedicatedServer)
    {
        FillGroundHoles();
    }

    const AGameStateBase* GameState = GetWorld()->GetGameState();
    const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const double Period = FMath::Max(0.01, static_cast<double>(SwingPeriod));
    SwingOffset = FMath::Max(0.f, SwingAmplitude) * FMath::Sin(2.0 * PI * FMath::Fmod(Now, Period) / Period);
    HangingItem->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset));
    UpdateHookPosition();
}

void AVTCranePawn::FillGroundHoles()
{
    bGroundFilled = true;
    TMap<FName, UMaterialInterface*> Looks;
    TArray<UStaticMeshComponent*> Grounds;
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
        if (!Mesh || !Mesh->GetStaticMesh()) continue;
        const FVector Extent = Mesh->Bounds.BoxExtent;
        if (Mesh->GetStaticMesh()->GetName().StartsWith(TEXT("SM_VT_Arena_")))
        {
            Looks.Add(Mesh->GetStaticMesh()->GetFName(), Mesh->GetMaterial(0));
        }
        else if (!Mesh->IsVisible() && Mesh->IsQueryCollisionEnabled() && FMath::Min(Extent.X, Extent.Y) > 1000.0 && Extent.Z < 50.0)
        {
            Grounds.Add(Mesh);
        }
    }
    for (UStaticMeshComponent* Ground : Grounds)
    {
        const FName Surface = GetArenaProxySurface(*Ground);
        UMaterialInterface* const* Look = Looks.Find(Surface);
        if (!Look || !*Look || !GroundFillMaterial) continue;
        UStaticMeshComponent* Fill = NewObject<UStaticMeshComponent>(this);
        Fill->SetupAttachment(RootComponent);
        Fill->SetAbsolute(true, true, true);
        Fill->SetStaticMesh(Ground->GetStaticMesh());
        Fill->SetCollisionProfileName(TEXT("NoCollision"));
        Fill->SetOnlyOwnerSee(true);
        Fill->SetCastShadow(false);
        Fill->SetWorldTransform(Ground->GetComponentTransform());
        Fill->AddWorldOffset(FVector(0.0, 0.0, -1.0));
        Fill->RegisterComponent();
        UMaterialInstanceDynamic* Material = Fill->CreateDynamicMaterialInstance(0, GroundFillMaterial);
        for (const TPair<FName, FName>& Map : { TPair<FName, FName>(TEXT("BaseColor"), TEXT("BaseColor")),
            TPair<FName, FName>(TEXT("Normal"), TEXT("Normal")), TPair<FName, FName>(TEXT("RoughnessMap"), TEXT("Roughness")) })
        {
            UTexture* Texture = nullptr;
            if ((*Look)->GetTextureParameterValue(Map.Key, Texture) && Texture) Material->SetTextureParameterValue(Map.Value, Texture);
        }
        // centimetres per repeat, as in Art/Source/Arena/build_arena_art.py
        Material->SetScalarParameterValue(TEXT("TileSize"), Surface == TEXT("SM_VT_Arena_Tile") ? 300.f : 400.f);
    }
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
        SetActorLocationAndRotation(Position, Tower->GetActorRotation());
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
    return Top ? static_cast<float>(FVector::DotProduct(Top->GetActorLocation() - Tower->GetActorLocation(), Tower->GetActorRightVector())) : 0.f;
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
