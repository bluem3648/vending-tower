#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../VTTypes.h"
#include "VTStackItem.generated.h"

class AVTTower;
class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS(Blueprintable)
class VENDINGTOWER_API AVTStackItem : public AActor
{
    GENERATED_BODY()

public:
    AVTStackItem();

    UFUNCTION(BlueprintPure, Category="VT|Items")
    float GetCurrentHP() const { return CurrentHP; }

    UFUNCTION(BlueprintPure, Category="VT|Items")
    float GetMaxHP() const { return MaxHP; }

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintImplementableEvent, Category="VT|Items")
    void ReceiveHPChanged(float NewHP, float NewMaxHP);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Items")
    TObjectPtr<UStaticMeshComponent> ItemMesh;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    EVTItemKind ItemKind = EVTItemKind::Can;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    float Width = 40.f;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    float Height = 50.f;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    float CenterOffset = 0.f;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    float DropFromZ = 0.f;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    float MaxHP = 30.f;

    UPROPERTY(ReplicatedUsing=OnRep_CurrentHP, BlueprintReadOnly, Category="VT|Items")
    float CurrentHP = 30.f;

private:
    friend class AVTTower;
    friend class FVTItemImpactTest;

    void InitializeItem(const FVTItemType& Type, float Offset, float DropZ, float InitialHP);
    bool ApplyStackDamage(float Amount);
    void UpdateMeshVisual();

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastImpact(FVector_NetQuantizeNormal Direction, bool bHeavy);

    UFUNCTION()
    void OnRep_CurrentHP();

    UPROPERTY(VisibleAnywhere, Category="VT|Items")
    TObjectPtr<UBoxComponent> ItemCollision;

    UPROPERTY(Replicated)
    TObjectPtr<UStaticMesh> SelectedMesh;

    /** 이 아이템의 디자인 (아트 MI_VT_Item_*). 서버가 고르고 처음 한 번 복제 */
    UPROPERTY(Replicated)
    TObjectPtr<UMaterialInterface> SelectedMaterial;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DamageMaterial;

    /** 머티리얼 Damage(0~1) = 1 - HP/MaxHP */
    void UpdateDamageMaterial();

    UPROPERTY(Replicated)
    double DropStartServerTime = 0.0;

    UPROPERTY(Replicated)
    bool bHasDrop = false;

    FVector RestMeshLocation = FVector::ZeroVector;
    float DropElapsed = 0.f;
    FQuat RestMeshRotation = FQuat::Identity;
    FVector ImpactDirection = FVector::ForwardVector;
    float ImpactElapsed = 0.f;
    float ImpactDuration = 0.f;
    float ImpactStrength = 0.f;
    bool bLandSoundPlayed = false;
};
