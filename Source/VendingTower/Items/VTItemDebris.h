#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../VTTypes.h"
#include "VTItemDebris.generated.h"

class UInstancedStaticMeshComponent;

// One local, collision-free batch per impact. It outlives the item when it breaks.
UCLASS(NotBlueprintable, Transient)
class AVTItemDebris : public AActor
{
    GENERATED_BODY()

public:
    AVTItemDebris();
    static void Burst(UWorld* World, EVTItemKind Kind, FVector Origin, FVector Outward,
                      float GroundZ, bool bHeavy, bool bBroken);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Chips;

    struct FChip
    {
        FVector Velocity;
        FVector SpinAxis;
        float SpinRate;
        FVector Scale;
    };
    TArray<FChip> Motion;
    TArray<FTransform> Poses;
    float Floor = 0.f;
    float Age = 0.f;
    float Duration = 0.f;
};
