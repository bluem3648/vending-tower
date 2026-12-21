#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VTSkillActors.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UProjectileMovementComponent;
class UPoseableMeshComponent;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;

/** E: an item pulled out of the vending machine and thrown. Nearly straight, a little gravity. */
UCLASS(NotBlueprintable)
class VENDINGTOWER_API AVTThrownItem : public AActor
{
    GENERATED_BODY()

public:
    AVTThrownItem();
    void Launch(const FVector& Velocity, float InDamage);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USphereComponent> Collision;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UProjectileMovementComponent> Movement;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMesh>> Meshes;

    UPROPERTY(ReplicatedUsing=OnRep_MeshIndex)
    uint8 MeshIndex = 0;
    UFUNCTION()
    void OnRep_MeshIndex();

    UFUNCTION()
    void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

    float Damage = 15.f;
    FRotator Spin = FRotator(0.f, 0.f, 0.f);
    bool bDone = false;
};

/** Q: grappling hook. Sticks in a wall or the opponent; the owner is then pulled to it. */
UCLASS(NotBlueprintable)
class VENDINGTOWER_API AVTGrappleHook : public AActor
{
    GENERATED_BODY()

public:
    AVTGrappleHook();
    void Launch(const FVector& Velocity, float MaxFlightTime);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USphereComponent> Collision;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Head;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Cable;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UProjectileMovementComponent> Movement;

    UFUNCTION()
    void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
    void Missed();

    FTimerHandle MissTimer;
    bool bStuck = false;
};

/** Dash speed trail: one glowing streak segment that thins and fades. Cosmetic only. */
UCLASS(NotBlueprintable)
class VENDINGTOWER_API AVTSpeedStreak : public AActor
{
    GENERATED_BODY()

public:
    AVTSpeedStreak();
    static void Spawn(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Width);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Bar;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> Material;
    float Age = 0.f;
    float Width = 8.f;
    float Length = 0.f;
};

/** Dash afterimage: a frozen, glowing copy of the pose that fades out. Cosmetic only. */
UCLASS(NotBlueprintable)
class VENDINGTOWER_API AVTAfterimage : public AActor
{
    GENERATED_BODY()

public:
    AVTAfterimage();
    static void Spawn(USkeletalMeshComponent* Source, const FLinearColor& Color);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UPoseableMeshComponent> Pose;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> Material;
    float Age = 0.f;
};
