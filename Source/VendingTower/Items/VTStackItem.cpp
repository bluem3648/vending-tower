#include "VTStackItem.h"
#include "VTItemRules.h"
#include "../VTAudio.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "VTItemVisuals.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float DropDuration = 0.25f;
}

AVTStackItem::AVTStackItem()
{
    bReplicates = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    // Collision stays at the authoritative landing point while the mesh drops.
    USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("BottomPivot"));
    SetRootComponent(Pivot);

    ItemCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("ItemCollision"));
    ItemCollision->SetupAttachment(Pivot);
    ItemCollision->SetCollisionProfileName(TEXT("BlockAll"));
    ItemCollision->SetBoxExtent(FVector(Width * 0.5, Width * 0.5, Height * 0.5));
    ItemCollision->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5));

    ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ItemMesh"));
    ItemMesh->SetupAttachment(Pivot);
    ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    ItemMesh->SetStaticMesh(Cylinder.Object);
    VTItemVisuals::FitPrimitive(*ItemMesh, Width, Height);
}

void AVTStackItem::InitializeItem(const FVTItemType& Type, float Offset, float DropZ, float InitialHP)
{
    ItemKind = Type.Kind;
    Width = Type.Width;
    Height = Type.Height;
    SelectedMesh = Type.Mesh.LoadSynchronous();
    SelectedMaterial = Type.Designs.Num() > 0 ? Type.Designs[FMath::RandHelper(Type.Designs.Num())].LoadSynchronous() : nullptr;
    CenterOffset = Offset;
    DropFromZ = DropZ;
    MaxHP = InitialHP;
    CurrentHP = InitialHP;
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    DropStartServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    bHasDrop = true;
}

void AVTStackItem::BeginPlay()
{
    if (SelectedMesh)
    {
        ItemMesh->SetStaticMesh(SelectedMesh);
        ItemMesh->SetRelativeTransform(FTransform::Identity);
        ItemMesh->SetRelativeScale3D(FVector(VTItemRules::ItemScale));
        if (SelectedMaterial)
        {
            ItemMesh->SetMaterial(0, SelectedMaterial);
        }
        DamageMaterial = ItemMesh->CreateDynamicMaterialInstance(0);
    }
    else
    {
        VTItemVisuals::FitPrimitive(*ItemMesh, Width, Height);
    }

    ItemCollision->SetBoxExtent(FVector(Width * 0.5, Width * 0.5, Height * 0.5));
    ItemCollision->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5));
    RestMeshLocation = ItemMesh->GetRelativeLocation();

    if (GetNetMode() != NM_DedicatedServer && bHasDrop && DropFromZ > GetActorLocation().Z)
    {
        if (const AGameStateBase* GameState = GetWorld()->GetGameState())
        {
            DropElapsed = static_cast<float>(FMath::Max(0.0, GameState->GetServerWorldTimeSeconds() - DropStartServerTime));
        }
        ApplyDropVisual();
    }
    else
    {
        bLandSoundPlayed = true;
    }

    LastObservedHP = CurrentHP;
    Super::BeginPlay();
    UpdateDamageMaterial();
    ReceiveHPChanged(CurrentHP, MaxHP);
}

void AVTStackItem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    DropElapsed += DeltaSeconds;
    ApplyDropVisual();
}

void AVTStackItem::ApplyDropVisual()
{
    const float Progress = FMath::Clamp(DropElapsed / DropDuration, 0.f, 1.f);
    const double Offset = (DropFromZ - GetActorLocation().Z) * (1.f - Progress);
    ItemMesh->SetRelativeLocation(RestMeshLocation + FVector(0.0, 0.0, Offset));
    if (Progress >= 1.f && !bLandSoundPlayed && GetNetMode() != NM_DedicatedServer)
    {
        bLandSoundPlayed = true;
        VTAudio::PlayAt(this, VTAudio::ItemLandSound(ItemKind), GetActorLocation(), 0.85f, FMath::FRandRange(0.94f, 1.06f));
    }
    SetActorTickEnabled(Progress < 1.f);
}

bool AVTStackItem::ApplyStackDamage(float Amount)
{
    CurrentHP = FMath::Max(0.f, CurrentHP - Amount);
    UpdateDamageMaterial();
    ForceNetUpdate();
    return CurrentHP <= 0.f;
}

void AVTStackItem::OnRep_CurrentHP()
{
    if (HasActorBegunPlay())
    {
        if (GetNetMode() != NM_DedicatedServer && LastObservedHP >= 0.f && CurrentHP < LastObservedHP && CurrentHP > 0.f)
        {
            VTAudio::PlayAt(this, VTAudio::ItemHitSound(ItemKind), GetActorLocation(), 0.90f, FMath::FRandRange(0.94f, 1.06f));
        }
        LastObservedHP = CurrentHP;
        UpdateDamageMaterial();
        ReceiveHPChanged(CurrentHP, MaxHP);
    }
}

void AVTStackItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AVTStackItem, ItemKind, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, Width, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, Height, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, CenterOffset, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, DropFromZ, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, MaxHP, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, SelectedMesh, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, SelectedMaterial, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, DropStartServerTime, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AVTStackItem, bHasDrop, COND_InitialOnly);
    DOREPLIFETIME(AVTStackItem, CurrentHP);
}

void AVTStackItem::UpdateDamageMaterial()
{
    if (DamageMaterial)
    {
        const float Ratio = MaxHP > 0.f ? FMath::Clamp(CurrentHP / MaxHP, 0.f, 1.f) : 1.f;
        DamageMaterial->SetScalarParameterValue(TEXT("Damage"), 1.f - Ratio);
    }
}
