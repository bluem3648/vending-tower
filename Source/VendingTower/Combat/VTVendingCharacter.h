#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "VTImpact.h"
#include "VTVendingCharacter.generated.h"

class AVTPlayerController;
class UAnimMontage;
class UAnimSequence;
class UMaterialInterface;
class UPointLightComponent;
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

    /** 몽타주 없이 판정할 때 공격 시작부터 맞는 순간까지(초). 0이면 FallbackHitDelay */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
    float HitTime = 0.f;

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
    AVTVendingCharacter(const FObjectInitializer& ObjectInitializer);
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category="VT|Combat")
    bool IsGuarding() const { return bIsGuarding; }

    bool IsHitStunned() const;
    // Rooted while a punch or kick plays: no walking, no turning.
    bool IsAttackLocked() const;
    void StopForResult();
    void MakePracticeDummy();
    bool IsPracticeDummy() const { return bPracticeDummy; }

protected:
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual bool CanJumpInternal_Implementation() const override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnJumped_Implementation() override;
    virtual void Landed(const FHitResult& Hit) override;
    virtual void UnPossessed() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Camera")
    TObjectPtr<UCameraComponent> FollowCamera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VT|Art")
    TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

    // ---- 아트 (몽타주·AnimBP 가 없을 때 시퀀스를 직접 재생) ----

    /** 플레이어 순서(0, 1)별 몸통 머티리얼: 빨강 HOT PUNCH, 파랑 ICE KICK */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art")
    TArray<TObjectPtr<UMaterialInterface>> TeamMaterials;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> IdleAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> WalkAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> RunAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> JumpAirAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> JumpLoopAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> JumpLandAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> KickAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> GuardAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> GuardWalkAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> HitReactAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> VictoryAnim;

    /** 좌클릭 콤보 1~4단 (잽, 잽, 앞차기, 뒤돌려차기) */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TArray<TObjectPtr<UAnimSequence>> ComboAnims;

    /** 콤보 단계별 맞는 순간(초) */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TArray<float> ComboHitTimes;

    /** 이 시간 안에 다시 누르면 다음 콤보 단계 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") float ComboWindow = 0.6f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    FVTAttackSettings Punch;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    FVTAttackSettings Kick;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0"))
    float AttackTraceStart = 50.f;

    /** 피격 판정 하단 여유(발바닥 위 cm). 낮은 아이템도 맞고 평지 바닥에는 가려지지 않게 둔다 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0"))
    float AttackTraceBottomClearance = 5.f;

    /** 피격 판정 상단 오프셋(캐릭터 중심 위 cm) */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0"))
    float AttackTraceTopOffset = 60.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0.01"))
    float FallbackHitDelay = 0.2f;

    /** 가드 중 이동 속도 비율 (문서 03: 평소 50%) */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0", ClampMax="1"))
    float GuardSpeedScale = 0.5f;

    // Walk speed while a punch or kick plays.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0", ClampMax="1"))
    float AttackSpeedScale = 0.35f;

    // Freeze on a clean hit; the last combo hit and the kick freeze longer. Guarded hits freeze briefly.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    float HitStopDuration = 0.11f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    float HeavyHitStopDuration = 0.18f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat")
    float GuardHitStopDuration = 0.06f;

    /** 가드 중 피격 시 넉백 비율 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat", meta=(ClampMin="0", ClampMax="1"))
    float GuardKnockbackScale = 0.25f;

private:
    friend class UVTAnimNotify_Hit;
    friend class FVTPracticeDummyTest;
    friend class FVTPracticeStackTest;
    friend class FVTCombatFallbackTest;
    friend class FVTCharacterMotionTest;
    friend class UVTVendingMovementComponent;

    bool IsInResultPhase() const;

    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void StartJump();
    void PunchPressed();
    void KickPressed();
    void GuardPressed();
    void GuardReleased();

    UFUNCTION(Server, Reliable)
    void ServerAttack(EVTAttackType AttackType);

    UFUNCTION(Server, Reliable)
    void ServerSetGuarding(bool bNewGuarding);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastPlayAttack(EVTAttackType AttackType, uint8 Stage);

    UFUNCTION(NetMulticast, Reliable)
    void MulticastHitReact(FVector_NetQuantize ImpactLocation, AVTVendingCharacter* Source, EVTImpact Kind);

    UFUNCTION(NetMulticast, Unreliable)
    void MulticastGuardBlock(FVector_NetQuantize ImpactLocation, AVTVendingCharacter* Source);

    // Hit stop: freeze this character for a moment at the impact (attacker and target both).
    UFUNCTION(NetMulticast, Reliable)
    void MulticastHitStop(float Duration);
    void EndHitStop();
    FTimerHandle HitStopTimer;

    UFUNCTION()
    void OnRep_IsGuarding();

    UPROPERTY(ReplicatedUsing=OnRep_PracticeDummy)
    bool bPracticeDummy = false;

    UFUNCTION()
    void OnRep_PracticeDummy();

    void UpdateGuardMovement();
    void SetGuardingInternal(bool bNewGuarding);

    UPROPERTY(ReplicatedUsing=OnRep_IsGuarding, BlueprintReadOnly, Category="VT|Combat", meta=(AllowPrivateAccess="true"))
    bool bIsGuarding = false;

    float BaseWalkSpeed = 500.f;

    /** 시퀀스를 바꿔 끼운다 (바뀔 때만) */
    void PlayArtAnim(UAnimSequence* Anim, bool bLoop, float PlayRate = 1.f, float StartPosition = 0.f);
    void UpdateArtAnim();
    void UpdateTeamMaterial();
    void PlayImpact(const FVector& Location, AVTVendingCharacter* Source, EVTImpact Kind);
    void StartImpactRecoil(float Degrees, float Duration, FVector Direction);
    void UpdateHitFlash();
    void ClearImpact();

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> ImpactMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> ImpactOverlay;
    double FlashStart = 0.0;
    float FlashDuration = 0.f;
    float FlashStrength = 0.f;
    double RecoilStart = 0.0;
    float RecoilDuration = 0.f;
    float RecoilDegrees = 0.f;
    FVector RecoilDirection = FVector::ZeroVector;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CurrentArtAnim;
    UPROPERTY(VisibleAnywhere, Category="VT|Art")
    TObjectPtr<UPointLightComponent> HitFlash;

    double OneShotUntil = 0.0;
    double AttackMoveUntil = 0.0;
    double HitStunUntil = 0.0;
    double LastPunchTime = -100.0;
    uint8 ComboStage = 0;
    bool bTeamMaterialSet = false;
    bool bWasFalling = false;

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
    double NextFootstepTime = 0.0;
};

UCLASS()
class UVTVendingMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()

    friend class FVTCombatFallbackTest;

protected:
    virtual FVector ConstrainInputAcceleration(const FVector& InputAcceleration) const override;
    virtual void PhysicsRotation(float DeltaSeconds) override;
};
