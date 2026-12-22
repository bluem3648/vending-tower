#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "../VTTypes.h"
#include "VTCranePawn.generated.h"

class AVTTower;
class FPrimitiveComponentId;
class UCameraComponent;
class USpringArmComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class VENDINGTOWER_API AVTCranePawn : public APawn
{
    GENERATED_BODY()

public:
    AVTCranePawn();
    virtual void Tick(float DeltaSeconds) override;

    /** While stacking: everything in view in front of the tower except the ground, so nothing can cover it. */
    void AppendDropOccluders(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents);

    UFUNCTION(BlueprintSetter, BlueprintAuthorityOnly, Category="VT|Crane")
    void SetTower(AVTTower* NewTower);

    /** Lets the hanging item go right now (a click, or the AI). */
    void Drop();
    bool CanDropNow() const;
    /** Where the hanging item is along its swing, and where the middle of the stack's top is (cm). */
    float GetSwingOffset() const { return SwingOffset; }
    float GetSupportOffset() const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Crane")
    TObjectPtr<UStaticMeshComponent> CraneMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Crane")
    TObjectPtr<UStaticMeshComponent> HangingItem;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<USpringArmComponent> SpringArm;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Crane", meta=(ClampMin="0"))
    float SwingAmplitude = 60.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Crane", meta=(ClampMin="0.01"))
    float SwingPeriod = 1.6f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Crane", meta=(ClampMin="0"))
    float ReloadDelay = 0.8f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Crane", meta=(ClampMin="0"))
    float CraneClearance = 250.f;

private:
    friend class FVTCraneDropTest;
    friend class FVTCraneOcclusionTest;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetTower, ReplicatedUsing=OnRep_Tower,
        Category="VT|Crane", meta=(ExposeOnSpawn="true", AllowPrivateAccess="true"))
    TObjectPtr<AVTTower> Tower;

    UPROPERTY(ReplicatedUsing=OnRep_NextItemKind, BlueprintReadOnly, Category="VT|Crane",
        meta=(AllowPrivateAccess="true"))
    EVTItemKind NextItemKind = EVTItemKind::Can;

    UPROPERTY(ReplicatedUsing=OnRep_CanDrop, BlueprintReadOnly, Category="VT|Crane",
        meta=(AllowPrivateAccess="true"))
    bool bCanDrop = false;

    UPROPERTY()
    TObjectPtr<UStaticMesh> BoxPreviewMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CylinderPreviewMesh;

    UFUNCTION()
    void OnRep_Tower();

    UFUNCTION()
    void OnRep_NextItemKind();

    UFUNCTION()
    void OnRep_CanDrop();

    UFUNCTION(Server, Reliable)
    void Server_Drop(float Offset);

    bool HasOwnedTower() const;
    bool IsStacking() const;
    void Reload();
    void UpdateCranePosition();
    void UpdatePreviewVisibility();
    void UpdateHookPosition();
    bool bArtCrane = false;

    /** The merged arena ground has no faces under walls and stairs. Lays the same ground just below it,
        so hiding those leaves no holes. Only for the player at this machine. */
    void FillGroundHoles();
    bool bGroundFilled = false;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GroundFillMaterial;

    FTimerHandle ReloadTimer;
    float SwingOffset = 0.f;
    float PreviewHeightOffset = 0.f;
    bool bWasCanDrop = false;
};
