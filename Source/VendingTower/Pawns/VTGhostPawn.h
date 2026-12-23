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
    virtual bool IsSpectating() const override { return bSpectating; }
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    /** Server: this player's tower fell in the fight. It roams unseen until the round ends and touches nothing
        but the world: fighters, towers, thrown items and hooks all pass through. Call right after spawning. */
    void BecomeSpectator();

    virtual FVector GetTowerAnchor_Implementation() const override;

    /** AI, server: could a tower stand at this floor point? Same rules as for a player, except how close the explorer is. */
    bool CanTowerStandAt(const FVector& Floor, FVector& OutAnchor) const;
    /** AI, server: picks this floor point, checked exactly like a player's click. */
    bool PickAnchor(const FVector& Floor);

    /** The way to look at a tower standing here while stacking: straight at the longest line of the plate
        that is not inside a wall, from the open side. Without walls, the way the explorer looked at it. */
    float FindStackYaw(const FVector& Anchor) const;
    /** The plate is green right now / a spot has been picked (tutorial). */
    bool IsSpotReady() const { return bPreviewBuildable; }
    bool HasConfirmedSpot() const { return ConfirmedAnchor.IsSet(); }

protected:
    virtual void BeginPlay() override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Explore")
    TObjectPtr<UStaticMeshComponent> AnchorPreview;

    /** Stays on the spot that was clicked, until another one is */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Explore")
    TObjectPtr<UStaticMeshComponent> ConfirmedMark;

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

    /** How far ahead of the body the plate floats when nothing is in the way (cm). */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="1"))
    float PlateDistance = 350.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Explore", meta=(ClampMin="0", ClampMax="1"))
    float MinFloorNormalZ = 0.342f;    // 70 degrees

private:
    friend class FVTGhostAnchorTest;
    friend class FVTGhostSurfaceTest;
    friend class FVTArenaAnchorTest;
    friend class FVTTowerRevealTest;

    bool IsExploring() const;
    void ApplySpectatorCollision();

    UPROPERTY(ReplicatedUsing = OnRep_Spectating)
    bool bSpectating = false;

    UFUNCTION()
    void OnRep_Spectating() { ApplySpectatorCollision(); }
    bool TraceFloor(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    /** Where the plate floats: PlateDistance ahead along the crosshair, or closer, on whatever is in the way. */
    FVector GetAimedPlate() const;
    bool CanPlaceFrom(const FVector& Anchor) const;
    /** Where the tower stands when this surface is picked. The plate may sink a little into walls and slopes and may
        hang over an edge. False if it can't stand here. */
    bool ResolveAnchor(const FHitResult& Hit, FVector& OutAnchor) const;
    bool ResolvePlate(const FVector& Plate, FVector& OutAnchor) const;
    bool IsPlateHeld(const FVector& Anchor, const TArray<float>& Reach) const;
    /** MaxFeetZ: only count places to stand up to this height. */
    bool HasFighterRoom(const FVector& Anchor, double MaxFeetZ = 1.0e9) const;
    /** How far the plate shows from its middle, in evenly spread directions. */
    void MeasurePlate(const FVector& Anchor, int32 Directions, TArray<float>& OutReach) const;
    bool ValidateAnchor(const FVector& Location, FVector& ValidatedLocation) const;

    void ConfirmAnchor();

    UFUNCTION(Server, Unreliable)
    void Server_SetAnchorCandidate(FVector_NetQuantize10 Location);

    UFUNCTION(Server, Reliable)
    void Server_ConfirmAnchor(FVector_NetQuantize10 Location);

    /** The server took the spot: this is where the tower will stand */
    UFUNCTION(Client, Reliable)
    void Client_ShowConfirmed(FVector_NetQuantize10 Anchor);

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> PreviewMaterial;

    FVector FeetLocation = FVector::ZeroVector;    // where it last stood on the ground
    FBox ExploreBounds = FBox(ForceInit);
    TOptional<FVector> AnchorCandidate;
    TOptional<FVector> ConfirmedAnchor;
    TOptional<FVector> ConfirmedFrom;    // where the explorer was then
    double NextPreviewTime = 0.0;
    bool bPreviewBuildable = false;
    FVector PreviewSettle = FVector::ZeroVector;    // from the floating plate to where the tower would stand
    double NextCandidateTime = 0.0;
};
