#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VTHitPopup.generated.h"

UENUM()
enum class EVTHitWord : uint8
{
    Pow, Bam, Wham, Kaboom, Block
};

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Comic "POW!" sticker that pops at a hit, faces the camera, then fades. Cosmetic only, never replicated.
UCLASS(NotBlueprintable)
class VENDINGTOWER_API AVTHitPopup : public AActor
{
    GENERATED_BODY()

public:
    AVTHitPopup();

    static void Spawn(const UObject* WorldContext, const FVector& Location, EVTHitWord Word);

    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Card;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> Material;

    float Age = 0.f;
    float Roll = 0.f;
    float Size = 1.f;
    FVector Origin = FVector::ZeroVector;
};
