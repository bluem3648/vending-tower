#include "VTSkillActors.h"

#include "VTVendingCharacter.h"
#include "../VTAudio.h"
#include "../Items/VTItemRules.h"
#include "../Items/VTStackItem.h"
#include "../Items/VTTower.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const TCHAR* EnergyMaterialPath = TEXT("/Game/VendingTower/FX/M_VT_Energy.M_VT_Energy");
    const TCHAR* AfterimageMaterialPath = TEXT("/Game/VendingTower/FX/M_VT_Afterimage.M_VT_Afterimage");
    constexpr float AfterimageLife = 0.35f;
}

// ---------------------------------------------------------------- thrown item

AVTThrownItem::AVTThrownItem()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;

    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    Collision->InitSphereRadius(22.f);
    Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Collision->SetNotifyRigidBodyCollision(true);
    RootComponent = Collision;

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Collision);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetRelativeScale3D(FVector(VTItemRules::ItemScale * 1.3f));
    Mesh->SetRelativeLocation(FVector(0.f, 0.f, -20.f));

    for (const TCHAR* Path : {
        TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_Can.SM_VT_Item_Can"),
        TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_GlassBottle.SM_VT_Item_GlassBottle"),
        TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_PetBottle.SM_VT_Item_PetBottle"),
        TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_Snack.SM_VT_Item_Snack") })
    {
        ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Finder(Path);
        if (Finder.Get()) Meshes.Add(Finder.Get());
    }

    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->UpdatedComponent = Collision;
    Movement->InitialSpeed = 0.f;
    Movement->MaxSpeed = 4000.f;
    Movement->ProjectileGravityScale = 0.15f;   // nearly straight, a little drop
    Movement->bShouldBounce = false;
    InitialLifeSpan = 3.f;
}

void AVTThrownItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTThrownItem, MeshIndex);
}

void AVTThrownItem::Launch(const FVector& Velocity, float InDamage)
{
    Damage = InDamage;
    if (AActor* Thrower = GetOwner())
    {
        Collision->IgnoreActorWhenMoving(Thrower, true);
    }
    Collision->OnComponentHit.AddDynamic(this, &AVTThrownItem::OnHit);
    MeshIndex = Meshes.Num() > 0 ? static_cast<uint8>(FMath::RandRange(0, Meshes.Num() - 1)) : 0;
    OnRep_MeshIndex();
    Movement->Velocity = Velocity;
    Spin = FRotator(FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-360.f, 360.f), FMath::FRandRange(-720.f, 720.f));
}

void AVTThrownItem::OnRep_MeshIndex()
{
    if (Meshes.IsValidIndex(MeshIndex)) Mesh->SetStaticMesh(Meshes[MeshIndex]);
    if (Spin.IsZero()) Spin = FRotator(540.f, 0.f, 360.f);
}

void AVTThrownItem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Mesh->AddLocalRotation(Spin * DeltaSeconds);
}

void AVTThrownItem::OnHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
    if (bDone || !HasAuthority()) return;
    bDone = true;
    AVTVendingCharacter* Thrower = Cast<AVTVendingCharacter>(GetOwner());
    if (AVTVendingCharacter* Victim = Cast<AVTVendingCharacter>(OtherActor))
    {
        if (Victim != Thrower && !Victim->IsDead())
        {
            const FVector Dir = Movement->Velocity.GetSafeNormal2D();
            if (Victim->IsGuarding())
            {
                if (!Victim->IsPracticeDummy()) Victim->LaunchCharacter(Dir * 350.f, true, false);
                Victim->MulticastGuardBlock(Hit.ImpactPoint, Thrower);
                Victim->MulticastHitStop(Victim->GuardHitStopDuration);
            }
            else
            {
                Victim->ApplyFighterDamage(Damage, Thrower, true, Dir * 700.f + FVector::UpVector * 300.f);
                Victim->MulticastHitStop(Victim->HeavyHitStopDuration);
                if (Thrower) Thrower->MulticastHitStop(Thrower->HitStopDuration);
            }
        }
    }
    else if (const AVTStackItem* Item = Cast<AVTStackItem>(OtherActor))
    {
        AVTTower* Tower = Cast<AVTTower>(Item->GetOwner());
        if (Tower && Thrower && Thrower->HitTowerWithSkill(Tower, Damage))
        {
            Thrower->MulticastHitStop(Thrower->HitStopDuration);
        }
    }
    VTAudio::PlayAt(this, TEXT("SFX_VT_Hit_Tower_Can"), Hit.ImpactPoint, 0.9f, FMath::FRandRange(0.9f, 1.1f));
    SetLifeSpan(0.05f);
    Movement->StopMovementImmediately();
    SetActorHiddenInGame(true);
}

// ---------------------------------------------------------------- grappling hook

AVTGrappleHook::AVTGrappleHook()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;

    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    Collision->InitSphereRadius(14.f);
    Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Collision->SetNotifyRigidBodyCollision(true);
    RootComponent = Collision;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Energy(EnergyMaterialPath);

    Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
    Head->SetupAttachment(Collision);
    Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Head->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));   // cone tip along +X
    Head->SetRelativeScale3D(FVector(0.22f, 0.22f, 0.3f));
    if (Cone.Succeeded()) Head->SetStaticMesh(Cone.Object);

    Cable = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cable"));
    Cable->SetupAttachment(Collision);
    Cable->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cable->SetCastShadow(false);
    Cable->SetUsingAbsoluteLocation(true);
    Cable->SetUsingAbsoluteRotation(true);
    Cable->SetUsingAbsoluteScale(true);
    if (Cylinder.Succeeded()) Cable->SetStaticMesh(Cylinder.Object);
    if (Energy.Succeeded()) Cable->SetMaterial(0, Energy.Object);

    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->UpdatedComponent = Collision;
    Movement->InitialSpeed = 0.f;
    Movement->MaxSpeed = 8000.f;
    Movement->ProjectileGravityScale = 0.f;
    Movement->bRotationFollowsVelocity = true;
    InitialLifeSpan = 6.f;
}

void AVTGrappleHook::Launch(const FVector& Velocity, float MaxFlightTime)
{
    if (const AVTVendingCharacter* Explorer = Cast<AVTVendingCharacter>(GetOwner()); Explorer && Explorer->IsExplorer())
    {
        // picking a tower spot is secret: nobody else sees this hook, and it flies through the other explorers
        bOnlyRelevantToOwner = true;
        for (UStaticMeshComponent* Part : { Head.Get(), Cable.Get() })
        {
            Part->SetOnlyOwnerSee(true);
            Part->SetCastShadow(false);
        }
        for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It)
        {
            Collision->IgnoreActorWhenMoving(*It, true);
        }
    }
    if (AActor* Thrower = GetOwner())
    {
        Collision->IgnoreActorWhenMoving(Thrower, true);
    }
    Collision->OnComponentHit.AddDynamic(this, &AVTGrappleHook::OnHit);
    Movement->Velocity = Velocity;
    GetWorldTimerManager().SetTimer(MissTimer, this, &AVTGrappleHook::Missed, MaxFlightTime, false);
}

void AVTGrappleHook::Missed()
{
    if (bStuck) return;
    if (AVTVendingCharacter* Thrower = Cast<AVTVendingCharacter>(GetOwner()))
    {
        Thrower->OnHookMissed();
    }
    Destroy();
}

void AVTGrappleHook::OnHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
    if (bStuck || !HasAuthority()) return;
    bStuck = true;
    GetWorldTimerManager().ClearTimer(MissTimer);
    Movement->StopMovementImmediately();
    Movement->Deactivate();
    Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AVTVendingCharacter* Thrower = Cast<AVTVendingCharacter>(GetOwner());
    AActor* Target = Cast<AVTVendingCharacter>(OtherActor) && OtherActor != Thrower ? OtherActor : nullptr;
    if (Target)
    {
        AttachToActor(Target, FAttachmentTransformRules::KeepWorldTransform);
    }
    VTAudio::PlayAt(this, TEXT("SFX_VT_Hit_Tower_Can"), Hit.ImpactPoint, 0.8f, 0.7f);
    if (Thrower)
    {
        Thrower->OnHookHit(Hit.ImpactPoint, Target);
    }
}

void AVTGrappleHook::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetNetMode() == NM_DedicatedServer) return;
    const ACharacter* Thrower = Cast<ACharacter>(GetOwner());
    if (!Thrower || !Thrower->GetMesh()) return;
    // rope from the right hand to the hook
    const FVector From = Thrower->GetMesh()->GetSocketLocation(TEXT("socket_hand_r"));
    const FVector To = GetActorLocation();
    const FVector Span = To - From;
    const float Length = Span.Size();
    Cable->SetVisibility(Length > 5.f);
    if (Length <= 5.f) return;
    Cable->SetWorldLocationAndRotation((From + To) * 0.5f, FRotationMatrix::MakeFromZ(Span / Length).Rotator());
    Cable->SetWorldScale3D(FVector(0.035f, 0.035f, Length / 100.f));   // engine cylinder: 100 tall, 100 wide
}

// ---------------------------------------------------------------- speed streak

namespace { constexpr float StreakLife = 0.32f; }

AVTSpeedStreak::AVTSpeedStreak()
{
    PrimaryActorTick.bCanEverTick = true;
    Bar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bar"));
    RootComponent = Bar;
    Bar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bar->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (Cylinder.Succeeded()) Bar->SetStaticMesh(Cylinder.Object);
}

void AVTSpeedStreak::Spawn(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float InWidth)
{
    const FVector Span = To - From;
    const float Len = Span.Size();
    if (!World || World->GetNetMode() == NM_DedicatedServer || Len < 1.f) return;
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, EnergyMaterialPath);
    if (!Base) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AVTSpeedStreak* Streak = World->SpawnActor<AVTSpeedStreak>((From + To) * 0.5f, FRotationMatrix::MakeFromZ(Span / Len).Rotator(), Params);
    if (!Streak) return;
    Streak->Width = InWidth;
    Streak->Length = Len + InWidth;   // overlap the next segment: no gaps
    Streak->Material = UMaterialInstanceDynamic::Create(Base, Streak);
    Streak->Material->SetVectorParameterValue(TEXT("Color"), Color);
    Streak->Material->SetScalarParameterValue(TEXT("Glow"), 1.5f);
    Streak->Bar->SetMaterial(0, Streak->Material);
    Streak->Bar->SetWorldScale3D(FVector(InWidth / 100.f, InWidth / 100.f, Streak->Length / 100.f));
    Streak->SetLifeSpan(StreakLife + 0.05f);
}

void AVTSpeedStreak::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    const float Left = FMath::Clamp(1.f - Age / StreakLife, 0.f, 1.f);
    if (Material) Material->SetScalarParameterValue(TEXT("Fade"), Left * 1.6f);
    const float W = FMath::Max(0.1f, Width * Left) / 100.f;   // thins out as it fades
    Bar->SetWorldScale3D(FVector(W, W, Length / 100.f));
}

// ---------------------------------------------------------------- afterimage

AVTAfterimage::AVTAfterimage()
{
    PrimaryActorTick.bCanEverTick = true;
    Pose = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Pose"));
    RootComponent = Pose;
    Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Pose->SetCastShadow(false);
}

void AVTAfterimage::Spawn(USkeletalMeshComponent* Source, const FLinearColor& Color)
{
    UWorld* World = Source ? Source->GetWorld() : nullptr;
    if (!World || World->GetNetMode() == NM_DedicatedServer || !Source->GetSkeletalMeshAsset()) return;
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, AfterimageMaterialPath);
    if (!Base) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AVTAfterimage* Ghost = World->SpawnActor<AVTAfterimage>(Source->GetComponentLocation(), Source->GetComponentRotation(), Params);
    if (!Ghost) return;
    Ghost->Pose->SetWorldScale3D(Source->GetComponentScale());
    Ghost->Pose->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset());
    Ghost->Pose->CopyPoseFromSkeletalComponent(Source);
    Ghost->Material = UMaterialInstanceDynamic::Create(Base, Ghost);
    Ghost->Material->SetVectorParameterValue(TEXT("Color"), Color);
    for (int32 Slot = 0; Slot < Ghost->Pose->GetNumMaterials(); ++Slot)
    {
        Ghost->Pose->SetMaterial(Slot, Ghost->Material);
    }
    Ghost->SetLifeSpan(AfterimageLife + 0.05f);
}

void AVTAfterimage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    if (Material) Material->SetScalarParameterValue(TEXT("Fade"), FMath::Clamp(1.f - Age / AfterimageLife, 0.f, 1.f) * 0.9f);
}
