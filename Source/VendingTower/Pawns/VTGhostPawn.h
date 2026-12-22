#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "../Combat/VTVendingCharacter.h"
#include "Misc/Optional.h"
#include "../VTTowerAnchorProvider.h"
#include "VTGhostPawn.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

/**
 * Explore phase: our character, see-through grey. It walks, jumps, dashes and hooks exactly like in the fight,
 * so a tower can only go where a fighter can get to. The tower goes where the crosshair points, close by.
 */
UCLASS()
class VENDINGTOWER_API AVTGhostPawn : public AVTVendingCharacter, public IVTTowerAnchorProvider
{
    GENERATED_BODY()

public:
    AVTGhostPawn(const FObjectInitializer& ObjectInitializer);
    virtual bool IsExplorer() const override { return true; }
    virtual void Tick(float DeltaSeconds) override;

    virtual FVector GetTowerAnchor_Implementation() const override;

    /** AI, server: could a tower stand at this floor point? Same rules as for a player, except how close the explorer is. */
    bool CanTowerStandAt(const FVector& Floor, FVector& OutAnchor) const;
    /** AI, server: picks this floor point, checked exactly like a player's click. */
    bool PickAnchor(const FVector& Floor);

protected:
    virtual void BeginPlay() override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Explore")
    TObjectPtr<UStaticMeshComponent> AnchorPreview;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GhostBodyMaterial;

    // Spawn-relative fallback for maps without a VTExploreBounds trigger box.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore")
    FVector ExploreHalfExtent = FVector(2500.0, 2500.0, 1000.0);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="1"))
    float FloorTraceDistance = 1000.f;

    /** How far from the body the tower spot can be (cm). */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="1"))
    float PlaceRange = 500.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="0", ClampMax="1"))
    float MinFloorNormalZ = 0.6f;

private:
    friend class FVTGhostAnchorTest;
    friend class FVTGhostSurfaceTest;
    friend class FVTArenaAnchorTest;

    bool IsExploring() const;
    bool TraceFloor(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    /** The surface under the crosshair. Aiming at a wall or too far away: the one below that point. */
    bool TraceAimedSurface(FHitResult& Hit) const;
    bool CanPlaceFrom(const FVector& Anchor) const;
    /** Where the tower stands when this surface is picked: on top of its bumps, clear of walls. False if it can't stand here. */
    bool ResolveAnchor(const FHitResult& Hit, FVector& OutAnchor) const;
    bool HasFighterRoom(const FVector& Anchor) const;
    bool ValidateAnchor(const FVector& Location, FVector& ValidatedLocation) const;

    void ConfirmAnchor();

    UFUNCTION(Server, Unreliable)
    void Server_SetAnchorCandidate(FVector_NetQuantize10 Location);

    UFUNCTION(Server, Reliable)
    void Server_ConfirmAnchor(FVector_NetQuantize10 Location);

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> PreviewMaterial;

    FVector FeetLocation = FVector::ZeroVector;    // where it last stood on the ground
    FBox ExploreBounds = FBox(ForceInit);
    TOptional<FVector> AnchorCandidate;
    TOptional<FVector> ConfirmedAnchor;
    double NextPreviewTime = 0.0;
    double NextCandidateTime = 0.0;
};
