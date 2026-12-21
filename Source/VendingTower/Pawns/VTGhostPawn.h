#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/DefaultPawn.h"
#include "Misc/Optional.h"
#include "../VTTowerAnchorProvider.h"
#include "VTGhostPawn.generated.h"

class UCameraComponent;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;
class USpringArmComponent;
struct FInputActionValue;

UCLASS()
class VENDINGTOWER_API AVTGhostPawn : public ADefaultPawn, public IVTTowerAnchorProvider
{
    GENERATED_BODY()

public:
    AVTGhostPawn();
    virtual void Tick(float DeltaSeconds) override;

    virtual FVector GetTowerAnchor_Implementation() const override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<USpringArmComponent> SpringArm;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Explore")
    TObjectPtr<UStaticMeshComponent> AnchorPreview;

    /** Our character, see-through grey, floating in the air while picking the tower spot. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Explore")
    TObjectPtr<USkeletalMeshComponent> GhostBody;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GhostBodyMaterial;

    // Spawn-relative fallback for maps without a VTExploreBounds trigger box.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore")
    FVector ExploreHalfExtent = FVector(2500.0, 2500.0, 1000.0);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="1"))
    float FloorTraceDistance = 2200.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="0", ClampMax="1"))
    float MinFloorNormalZ = 0.95f;

private:
    friend class FVTGhostAnchorTest;

    bool IsExploring() const;
    bool TraceFloor(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    bool TraceBelowPawn(FHitResult& Hit) const;
    bool IsBuildableHit(const FHitResult& Hit) const;
    bool HasFighterRoom(const FVector& Anchor) const;
    bool ValidateAnchor(const FVector& Location, FVector& ValidatedLocation) const;

    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void FlyUpDown(const FInputActionValue& Value);
    void ConfirmAnchor();

    UFUNCTION(Server, Unreliable)
    void Server_SetAnchorCandidate(FVector_NetQuantize10 Location);

    UFUNCTION(Server, Reliable)
    void Server_ConfirmAnchor(FVector_NetQuantize10 Location);

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> PreviewMaterial;

    FVector SpawnLocation = FVector::ZeroVector;
    FBox ExploreBounds = FBox(ForceInit);
    TOptional<FVector> AnchorCandidate;
    TOptional<FVector> ConfirmedAnchor;
    double NextPreviewTime = 0.0;
    double NextCandidateTime = 0.0;
};
