#include "VTItemDebris.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    struct FFragmentStyle
    {
        FLinearColor Tint;
        FVector SizeCm;
    };

    FFragmentStyle FragmentStyle(EVTItemKind Kind)
    {
        switch (Kind)
        {
        case EVTItemKind::Snack:       return {FLinearColor(1.f, .52f, .06f), FVector(3.3, 2.6, 1.5)};
        case EVTItemKind::PetBottle:   return {FLinearColor(.15f, .65f, 1.f), FVector(4.5, 2.4, .6)};
        case EVTItemKind::GlassBottle: return {FLinearColor(.38f, 1.f, .78f), FVector(5.2, 1.5, .8)};
        default:                       return {FLinearColor(.83f, .87f, .94f), FVector(4.2, 2.1, .55)};
        }
    }
}

AVTItemDebris::AVTItemDebris()
{
    PrimaryActorTick.bCanEverTick = true;
    Chips = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Chips"));
    SetRootComponent(Chips);
    Chips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Chips->SetCanEverAffectNavigation(false);
    Chips->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Chips->SetStaticMesh(Cube.Object);
    Chips->SetMaterial(0, Material.Object);
}

void AVTItemDebris::Burst(UWorld* World, EVTItemKind Kind, FVector Origin, FVector Outward,
                          float GroundZ, bool bHeavy, bool bBroken)
{
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;
    AVTItemDebris* FX = World->SpawnActor<AVTItemDebris>(Origin, FRotator::ZeroRotator);
    if (!FX) return;

    const FFragmentStyle Style = FragmentStyle(Kind);
    if (UMaterialInstanceDynamic* Tint = FX->Chips->CreateDynamicMaterialInstance(0))
    {
        Tint->SetVectorParameterValue(TEXT("Color"), Style.Tint);
    }
    const int32 Count = bBroken ? 15 : (bHeavy ? 9 : 5);
    const float Power = bBroken ? 1.45f : (bHeavy ? 1.2f : 1.f);
    FX->Floor = FMath::Min(0.f, static_cast<float>(GroundZ + 1.f - Origin.Z));
    FX->Duration = FMath::Clamp(.42f + FMath::Sqrt(-2.f * FX->Floor / 980.f), .65f, 1.7f);
    FX->SetLifeSpan(FX->Duration + .1f);
    FX->Motion.Reserve(Count);
    FX->Poses.Reserve(Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const float Spread = bBroken ? 180.f : 78.f;
        const FVector Radial = Outward.RotateAngleAxis(FMath::FRandRange(-Spread, Spread), FVector::UpVector);
        const FVector Velocity = Radial * FMath::FRandRange(85.f, 185.f) * Power
            + FVector::UpVector * FMath::FRandRange(55.f, 145.f) * Power;
        const FVector Scale = Style.SizeCm * FMath::FRandRange(.007f, .014f) * Power;
        FX->Motion.Add(FChip{Velocity, FMath::VRand(), FMath::FRandRange(9.f, 23.f), Scale});
        FX->Poses.Emplace(FMath::VRand().Rotation(), Radial * 2.f, Scale);
    }
    FX->Chips->AddInstances(FX->Poses, false, false, false);
}

void AVTItemDebris::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    if (Age >= Duration)
    {
        Destroy();
        return;
    }
    const float Fade = FMath::Clamp((Duration - Age) / .18f, 0.f, 1.f);
    for (int32 Index = 0; Index < Motion.Num(); ++Index)
    {
        FChip& Chip = Motion[Index];
        FTransform& Pose = Poses[Index];
        FVector Position = Pose.GetLocation() + Chip.Velocity * DeltaSeconds;
        Position.Z -= 490.f * DeltaSeconds * DeltaSeconds;
        Chip.Velocity.Z -= 980.f * DeltaSeconds;
        if (Position.Z <= Floor)
        {
            Position.Z = Floor;
            Chip.Velocity *= FVector(.55, .55, -.22);
            Chip.SpinRate *= .45f;
        }
        Pose.SetLocation(Position);
        Pose.SetRotation((FQuat(Chip.SpinAxis, Chip.SpinRate * DeltaSeconds) * Pose.GetRotation()).GetNormalized());
        Pose.SetScale3D(Chip.Scale * Fade);
    }
    Chips->BatchUpdateInstancesTransforms(0, Poses, false, true, true);
}
