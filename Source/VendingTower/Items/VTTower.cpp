#include "VTTower.h"
#include "../AI/VTBotController.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

#include "VTItemRules.h"
#include "VTItemVisuals.h"
#include "VTStackItem.h"
#include "VTItemDebris.h"
#include "../VTAudio.h"
#include "../VTPlayerController.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // the ghost lets the base rest on bumps up to 60 above the ground around them (VTGhostPawn MaxBump)
    constexpr float MaxBaseDrop = 65.f;
}

AVTTower::AVTTower()
{
    // 아트 아이템(메시·디자인)이 들어 있는 표. 없으면 종류별 기본값(엔진 도형)을 쓴다
    static ConstructorHelpers::FObjectFinder<UDataTable> DefaultItemTypes(TEXT("/Game/VendingTower/Items/DT_VT_ItemTypes.DT_VT_ItemTypes"));
    if (DefaultItemTypes.Succeeded())
    {
        ItemTypes = DefaultItemTypes.Object;
    }
    bReplicates = true;
    StackItemClass = AVTStackItem::StaticClass();
    GradeMultipliers.Add(EVTLandingGrade::Perfect, 1.5f);
    GradeMultipliers.Add(EVTLandingGrade::Good, 1.f);
    GradeMultipliers.Add(EVTLandingGrade::Risky, 0.5f);

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BottomPivot")));
    BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
    BaseMesh->SetupAttachment(GetRootComponent());
    BaseMesh->SetCollisionProfileName(TEXT("BlockAll"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    BaseMesh->SetStaticMesh(Cylinder.Object);
    MissPrimitive = Cylinder.Object;
    VTItemVisuals::FitPrimitive(*BaseMesh, BaseWidth, BaseHeight);
}

void AVTTower::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    VTItemVisuals::FitPrimitive(*BaseMesh, BaseWidth, BaseHeight);
}

void AVTTower::BeginPlay()
{
    if (HasAuthority()) RefreshOwnerPlayerState();
    Super::BeginPlay();
    ExtendBaseToFloor();
    if (GetNetMode() != NM_DedicatedServer)
    {
        MatchBaseToFloor();
    }
}

void AVTTower::ExtendBaseToFloor()
{
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VTTowerFloor), false, this);
    float Drop = 0.f;
    for (int32 Step = 0; Step <= 8; ++Step)    // centre and rim
    {
        const FVector Offset = Step == 8 ? FVector::ZeroVector : FRotator(0.0, Step * 45.0, 0.0).Vector() * (BaseWidth * .45f);
        const FVector Start = GetActorLocation() + Offset + FVector(0, 0, 5);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 5 + MaxBaseDrop), ECC_Visibility, Query) && !Hit.bStartPenetrating)
        {
            Drop = FMath::Max(Drop, static_cast<float>(GetActorLocation().Z - Hit.ImpactPoint.Z));
        }
    }
    if (Drop < 1.f) return;
    VTItemVisuals::FitPrimitive(*BaseMesh, BaseWidth, BaseHeight + Drop);
    BaseMesh->AddRelativeLocation(FVector(0.0, 0.0, -Drop));
}

void AVTTower::MatchBaseToFloor()
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(VTTowerFloor), true, this);
    Query.bReturnFaceIndex = true;
    FHitResult Hit;
    // on a narrow ledge the centre can hang over the edge: then take the floor under the rim
    bool bFloor = false;
    const float Rim = BaseWidth * .45f;
    for (const FVector& Offset : { FVector::ZeroVector, FVector(Rim, 0, 0), FVector(-Rim, 0, 0), FVector(0, Rim, 0), FVector(0, -Rim, 0) })
    {
        const FVector Start = GetActorLocation() + Offset + FVector(0, 0, 20);
        bFloor = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 20 + MaxBaseDrop), ECC_Visibility, Query);
        if (bFloor) break;
    }
    if (!bFloor) return;
    UPrimitiveComponent* Floor = Hit.GetComponent();
    if (!Floor) return;

    UMaterialInterface* Look = nullptr;
    if (Floor->IsVisible())
    {
        int32 Section = 0;
        Look = Hit.FaceIndex != INDEX_NONE ? Floor->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section) : nullptr;
        if (!Look) Look = Floor->GetMaterial(0);
    }
    else if (const UMaterialInterface* Proxy = Floor->GetMaterial(0))
    {
        // Arena floors are hidden blockout proxies (MI_VT_Blockout_<Kind>) under collisionless art (SM_VT_Arena_<Kind>)
        FString Kind = Proxy->GetName();
        if (Kind.RemoveFromStart(TEXT("MI_VT_Blockout_")))
        {
            const FString Want = TEXT("SM_VT_Arena_") + Kind.Replace(TEXT("_"), TEXT(""));
            for (TActorIterator<AStaticMeshActor> It(GetWorld()); It && !Look; ++It)
            {
                const UStaticMeshComponent* Art = It->GetStaticMeshComponent();
                if (Art && Art->GetStaticMesh() && Art->GetStaticMesh()->GetName() == Want)
                {
                    Look = Art->GetMaterial(0);
                }
            }
        }
        if (!Look) Look = const_cast<UMaterialInterface*>(Proxy);
    }
    if (Look)
    {
        BaseMesh->SetMaterial(0, Look);
    }
}

void AVTTower::SetOwner(AActor* NewOwner)
{
    Super::SetOwner(NewOwner);
    if (HasAuthority()) RefreshOwnerPlayerState();
}

void AVTTower::RefreshOwnerPlayerState()
{
    const AController* Controller = Cast<AController>(GetOwner());
    OwnerPlayerState = Controller ? Controller->GetPlayerState<APlayerState>() : nullptr;
}

void AVTTower::Destroyed()
{
    if (HasAuthority())
    {
        for (AVTStackItem* Item : Items)
        {
            if (IsValid(Item)) Item->Destroy();
        }
    }
    Super::Destroyed();
}

float AVTTower::GetTopItemHP_Implementation() const
{
    const AVTStackItem* Top = GetTopItem();
    return IsValid(Top) ? Top->GetCurrentHP() : -1.f;
}

float AVTTower::GetTopItemMaxHP_Implementation() const
{
    const AVTStackItem* Top = GetTopItem();
    return IsValid(Top) ? Top->GetMaxHP() : -1.f;
}

float AVTTower::GetTopZ() const
{
    return static_cast<float>(GetActorLocation().Z) + BaseHeight + TowerHeight;
}

AVTStackItem* AVTTower::GetTopItem() const
{
    return Items.IsEmpty() ? nullptr : Items.Last().Get();
}

bool AVTTower::GetItemType(EVTItemKind Kind, FVTItemType& OutType) const
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(VTItemRules::Kinds); ++Index)
    {
        if (VTItemRules::Kinds[Index] != Kind) continue;

        OutType = VTItemRules::DefaultType(Kind);
        if (ItemTypes && ItemTypes->GetRowStruct() == FVTItemType::StaticStruct())
        {
            const FVTItemType* Row = ItemTypes->FindRow<FVTItemType>(VTItemRules::RowNames[Index], TEXT("VT tower"), false);
            if (Row && Row->Kind == Kind &&
                FMath::IsFinite(Row->Width) && Row->Width >= 1.f &&
                FMath::IsFinite(Row->Height) && Row->Height >= 1.f &&
                FMath::IsFinite(Row->BaseHP) && Row->BaseHP >= 1.f &&
                FMath::IsFinite(Row->SpawnWeight) && Row->SpawnWeight >= 0.f)
            {
                OutType = *Row;
            }
        }
        OutType.Width *= VTItemRules::ItemScale;
        OutType.Height *= VTItemRules::ItemScale;
        return true;
    }
    OutType = FVTItemType{};
    return false;
}

EVTItemKind AVTTower::RollNextItemKind() const
{
    if (!HasAuthority()) return EVTItemKind::Can;

    TArray<FVTItemType> Types;
    Types.Reserve(UE_ARRAY_COUNT(VTItemRules::Kinds));
    for (const EVTItemKind Kind : VTItemRules::Kinds)
    {
        GetItemType(Kind, Types.AddDefaulted_GetRef());
    }
    return VTItemRules::SelectKind(Types, FMath::FRand());
}

void AVTTower::AddItem(EVTItemKind Kind, float DropOffset, float DropFromZ)
{
    if (!HasAuthority() || !FMath::IsFinite(DropOffset) || !FMath::IsFinite(DropFromZ)) return;

    AController* Controller = Cast<AController>(GetOwner());
    if (!VTMatch::IsPlayer(Controller) || VTMatch::GetPhase(Controller) != EVTMatchPhase::Stack) return;

    FVTItemType Type;
    if (!GetItemType(Kind, Type)) return;

    const AVTStackItem* Top = GetTopItem();
    const float SupportCenter = Top ? Top->CenterOffset : 0.f;
    const float SupportWidth = Top ? Top->Width : BaseWidth;
    const EVTLandingGrade Grade = VTItemRules::Grade(DropOffset, SupportCenter, SupportWidth);
    if (Grade == EVTLandingGrade::Miss)
    {
        FVector Location = GetActorLocation() + GetActorRightVector() * DropOffset;
        Location.Z = GetTopZ();
        Location.Z = FMath::Max(Location.Z, static_cast<double>(DropFromZ));
        // Under a roof (container, cabin, deck): start the fall just below the ceiling, not on top of it.
        const FVector Up(Location.X, Location.Y, GetTopZ() + 5.0);
        FHitResult Ceiling;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(VTMissCeiling), false, this);
        if (Location.Z > Up.Z && GetWorld()->LineTraceSingleByChannel(Ceiling, Up, Location, ECC_WorldStatic, Query))
        {
            Location.Z = FMath::Max(Up.Z, Ceiling.ImpactPoint.Z - Type.Height - 5.0);
        }
        MulticastShowMiss(Kind, Location, DropOffset >= SupportCenter ? 1.f : -1.f);
        VTMatch::ShowLandingGrade(Controller, Grade);
        return;
    }

    if (SpawnLandedItem(Type, DropOffset, DropFromZ, Grade))
    {
        VTMatch::ShowLandingGrade(Controller, Grade);
    }
}

FVector AVTTower::GetPracticeStackExtent(const FVTItemType& Can, int32 Count) const
{
    const float HalfWidth = FMath::Max(BaseWidth, Can.Width) * .5f;
    return FVector(HalfWidth, HalfWidth, (BaseHeight + Can.Height * Count) * .5f);
}

bool AVTTower::BuildPracticeStack(int32 Count)
{
    if (!HasAuthority() || GetOwner() || !Items.IsEmpty() || Count <= 0) return false;
    FVTItemType Can;
    if (!GetItemType(EVTItemKind::Can, Can)) return false;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        if (!SpawnLandedItem(Can, 0.f, GetTopZ(), EVTLandingGrade::Perfect)) return false;
    }
    bPracticeStack = true;
    return true;
}

bool AVTTower::SpawnLandedItem(const FVTItemType& Type, float Offset, float DropZ, EVTLandingGrade Grade)
{
    FVector Location = GetActorLocation() + GetActorRightVector() * Offset;
    Location.Z = GetTopZ();
    const float* Multiplier = GradeMultipliers.Find(Grade);
    const float InitialHP = Type.BaseHP * (Multiplier ? *Multiplier : 1.f);
    if (!StackItemClass || !FMath::IsFinite(InitialHP) || InitialHP <= 0.f) return false;

    const FTransform SpawnTransform(GetActorRotation(), Location);
    AVTStackItem* Item = GetWorld()->SpawnActorDeferred<AVTStackItem>(
        StackItemClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Item) return false;

    Item->InitializeItem(Type, Offset, DropZ, InitialHP);
    Item->FinishSpawning(SpawnTransform);
    if (!IsValid(Item)) return false;

    RefreshOwnerPlayerState();
    Items.Add(Item);
    RecalculateHeight();
    return true;
}

void AVTTower::ApplyDamageToTop(float Amount, AController* InstigatorController, bool bHeavy)
{
    if (!HasAuthority() || !FMath::IsFinite(Amount) || Amount <= 0.f) return;

    const AController* Attacker = InstigatorController;
    if (!VTMatch::IsPlayer(Attacker) || Attacker == GetOwner() || VTMatch::GetPhase(Attacker) != EVTMatchPhase::Fight) return;

    const APawn* Pawn = Attacker->GetPawn();
    DamageTop(Amount, Pawn ? GetActorLocation() - Pawn->GetActorLocation() : FVector::ForwardVector, bHeavy);
}

void AVTTower::ApplyHazardDamage(float Amount, const FVector& Push)
{
    if (!HasAuthority() || !FMath::IsFinite(Amount) || Amount <= 0.f || VTMatch::GetPhase(Cast<AController>(GetOwner())) != EVTMatchPhase::Fight) return;
    DamageTop(Amount, Push, true);
}

void AVTTower::DamageTop(float Amount, const FVector& Push, bool bHeavy)
{
    AVTStackItem* Top = GetTopItem();
    if (!IsValid(Top)) return;

    if (!Top->ApplyStackDamage(Amount))
    {
        Top->OnRep_CurrentHP();
        FVector Direction = Push.GetSafeNormal2D();
        if (Direction.IsNearlyZero()) Direction = FVector::ForwardVector;
        Top->MulticastImpact(Direction, bHeavy);
        return;
    }

    const FVector Location = Top->GetActorLocation();
    const EVTItemKind Kind = Top->ItemKind;
    const float ItemHeight = Top->Height;
    Items.Pop();
    Top->Destroy();
    RecalculateHeight();
    MulticastShowBreak(Kind, Location, ItemHeight);
    if (Items.IsEmpty())
    {
        OnTowerCollapsed.Broadcast(this);
    }
}

void AVTTower::RecalculateHeight()
{
    float NewHeight = 0.f;
    for (const AVTStackItem* Item : Items)
    {
        if (IsValid(Item)) NewHeight += Item->Height;
    }
    ForceNetUpdate();
    if (TowerHeight != NewHeight)
    {
        TowerHeight = NewHeight;
        OnRep_TowerHeight();
    }
}

void AVTTower::OnRep_TowerHeight()
{
    OnHeightChanged.Broadcast(TowerHeight);
}

void AVTTower::MulticastShowMiss_Implementation(EVTItemKind Kind, FVector Location, float LateralDirection)
{
    if (GetNetMode() == NM_DedicatedServer || !HasActorBegunPlay()) return;

    FVTItemType Type;
    if (!GetItemType(Kind, Type)) return;

    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.Owner = this;   // the crane view hides what stands in front of the tower, but not the tower's own things
    AActor* Debris = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    if (!Debris) return;

    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Debris);
    Debris->SetRootComponent(Mesh);
    UStaticMesh* Visual = Type.Mesh.LoadSynchronous();
    Mesh->SetStaticMesh(Visual ? Visual : MissPrimitive.Get());
    if (Visual)
    {
        Mesh->SetRelativeScale3D(FVector(VTItemRules::ItemScale));
    }
    else
    {
        VTItemVisuals::FitPrimitive(*Mesh, Type.Width, Type.Height);
    }
    Mesh->SetRelativeLocation(Mesh->GetRelativeLocation() + Location);
    Mesh->SetRelativeRotation(GetActorQuat() * Mesh->GetRelativeRotation().Quaternion());
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Mesh->SetCollisionObjectType(ECC_PhysicsBody);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);   // stacked items below
    Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    // Falls straight down from the crane, then bounces off whatever is under it (item edge or ground).
    UPhysicalMaterial* Bouncy = NewObject<UPhysicalMaterial>(Mesh);
    Bouncy->Restitution = 0.45f;
    Bouncy->Friction = 0.6f;
    Mesh->SetPhysMaterialOverride(Bouncy);
    Mesh->RegisterComponent();
    Mesh->SetSimulatePhysics(true);
    Mesh->AddAngularImpulseInDegrees(GetActorForwardVector() * (15.0 * LateralDirection), NAME_None, true);   // slight tilt toward the missed side
    Debris->SetLifeSpan(4.f);
}

void AVTTower::MulticastShowBreak_Implementation(EVTItemKind Kind, FVector Location, float ItemHeight)
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        const FVector Center = Location + FVector::UpVector * (ItemHeight * .5f);
        AVTItemDebris::Burst(GetWorld(), Kind, Center, FVector::ForwardVector, GetActorLocation().Z, false, true);
        VTAudio::PlayAt(this, VTAudio::ItemBreakSound(Kind), Center, 0.95f, FMath::FRandRange(0.94f, 1.06f));
        ReceiveItemBroken(Kind, Location);
    }
}

void AVTTower::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTTower, Items);
    DOREPLIFETIME(AVTTower, OwnerPlayerState);
    DOREPLIFETIME(AVTTower, TowerHeight);
}
