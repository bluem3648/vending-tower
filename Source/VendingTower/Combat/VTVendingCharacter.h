#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "VTVendingCharacter.generated.h"

class AVTPlayerController;
class UAnimMontage;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

UENUM()
enum class EVTAttackType : uint8
{
    Punch,
    Kick
};

USTRUCT(BlueprintType)
struct VENDINGTOWER_API FVTAttackSettings
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack")
    TObjectPtr<UAnimMontage> Montage;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float Cooldown = 0.5f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float Damage = 10.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float TraceEnd = 120.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="1"))
    float TraceRadius = 40.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float LaunchForward = 300.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float LaunchUp = 100.f;
};

UCLASS(Blueprintable)
class VENDINGTOWER_API AVTVendingCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    AVTVendingCharacter();

protected:
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void UnPossessed() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<UCameraComponent> FollowCamera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Art")
    TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    FVTAttackSettings Punch;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    FVTAttackSettings Kick;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0"))
    float AttackTraceStart = 50.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0.01"))
    float FallbackHitDelay = 0.2f;

private:
    friend class UVTAnimNotify_Hit;
    friend class FVTCombatFallbackTest;

    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void StartJump();
    void PunchPressed();
    void KickPressed();

    UFUNCTION(Server, Reliable)
    void ServerAttack(EVTAttackType AttackType);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastPlayAttack(EVTAttackType AttackType);

    AVTPlayerController* GetFightController() const;
    const FVTAttackSettings* GetAttackSettings(EVTAttackType AttackType) const;
    void HandleAttackNotify(const USkeletalMeshComponent* Mesh, int32 MontageInstanceId);
    void HandleAttackMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId);
    void CancelPendingHit();
    void ResolvePendingHit();
    void DoHitTrace(const FVTAttackSettings& Attack, AVTPlayerController* Attacker);

    TWeakObjectPtr<AVTPlayerController> PendingAttacker;
    EVTAttackType PendingAttack = EVTAttackType::Punch;
    int32 PendingMontageInstanceId = INDEX_NONE;
    FTimerHandle FallbackHitTimer;
    double NextPunchTime = 0.0;
    double NextKickTime = 0.0;
};
