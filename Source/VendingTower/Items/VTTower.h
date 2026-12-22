#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../VTTypes.h"
#include "../VTTowerInfo.h"
#include "VTTower.generated.h"

class APlayerState;
class AVTStackItem;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnHeightChanged, float, Height);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnTowerCollapsed, AVTTower*, Tower);

UCLASS(Blueprintable)
class VENDINGTOWER_API AVTTower : public AActor, public IVTTowerInfo
{
    GENERATED_BODY()
    friend class FVTCraneOcclusionTest;

public:
    AVTTower();
    virtual float GetTopItemHP_Implementation() const override;
    virtual float GetTopItemMaxHP_Implementation() const override;
    virtual void SetOwner(AActor* NewOwner) override;

    // Neutral target. Only the server needs this flag for hit validation.
    FVector GetPracticeStackExtent(const FVTItemType& Can, int32 Count) const;
    bool BuildPracticeStack(int32 Count);
    bool IsPracticeStack() const { return bPracticeStack; }

    UFUNCTION(BlueprintPure, Category="VT|Items")
    float GetTopZ() const;

    /** From the plate to the top of the stack */
    float GetHeight() const { return TowerHeight; }

    UFUNCTION(BlueprintPure, Category="VT|Items")
    AVTStackItem* GetTopItem() const;

    UFUNCTION(BlueprintPure, Category="VT|Items")
    int32 GetItemCount() const { return Items.Num(); }

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="VT|Items")
    void AddItem(EVTItemKind Kind, float DropOffset, float DropFromZ);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="VT|Items")
    void ApplyDamageToTop(float Amount, AController* InstigatorController, bool bHeavy = false);

    /** 맵의 위험 요소(지나가는 열차)가 맨 위 물건에 주는 피해. 싸움 단계에서만 듣는다 */
    void ApplyHazardDamage(float Amount, const FVector& Push);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="VT|Items")
    EVTItemKind RollNextItemKind() const;

    UFUNCTION(BlueprintPure, Category="VT|Items")
    bool GetItemType(EVTItemKind Kind, FVTItemType& OutType) const;

    UPROPERTY(BlueprintAssignable, Category="VT|Items")
    FVTOnHeightChanged OnHeightChanged;

    /** 싸움 중 마지막 아이템까지 부서져 탑이 완전히 무너졌을 때 서버에서 한 번 */
    UPROPERTY(BlueprintAssignable, Category="VT|Items")
    FVTOnTowerCollapsed OnTowerCollapsed;

protected:
    virtual void BeginPlay() override;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Destroyed() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintImplementableEvent, Category="VT|Items")
    void ReceiveItemBroken(EVTItemKind Kind, FVector Location);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Items")
    TObjectPtr<UStaticMeshComponent> BaseMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Items", meta=(RequiredAssetDataTags="RowStructure=/Script/VendingTower.VTItemType"))
    TObjectPtr<UDataTable> ItemTypes;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Items")
    TSubclassOf<AVTStackItem> StackItemClass;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Items")
    TMap<EVTLandingGrade, float> GradeMultipliers;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Items", meta=(ClampMin="1"))
    float BaseWidth = 100.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Items", meta=(ClampMin="1"))
    float BaseHeight = 10.f;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    TArray<TObjectPtr<AVTStackItem>> Items;

    UPROPERTY(Replicated, BlueprintReadOnly, Category="VT|Items")
    TObjectPtr<APlayerState> OwnerPlayerState;

    UPROPERTY(ReplicatedUsing=OnRep_TowerHeight, BlueprintReadOnly, Category="VT|Items")
    float TowerHeight = 0.f;

private:
    bool bPracticeStack = false;
    bool SpawnLandedItem(const FVTItemType& Type, float Offset, float DropZ, EVTLandingGrade Grade);
    void RefreshOwnerPlayerState();
    /** The plate under the stack takes the look of the floor it stands on. Cosmetic, every machine. */
    void MatchBaseToFloor();
    /** On bumps or a slope the plate reaches down to the ground under it, so the tower does not float. Every machine. */
    void ExtendBaseToFloor();
    void RecalculateHeight();
    void DamageTop(float Amount, const FVector& Push, bool bHeavy);

    UFUNCTION()
    void OnRep_TowerHeight();

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastShowMiss(EVTItemKind Kind, FVector Location, float LateralDirection);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastShowBreak(EVTItemKind Kind, FVector Location, float ItemHeight);

    UPROPERTY()
    TObjectPtr<UStaticMesh> MissPrimitive;
};
