#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "VTImpact.h"
#include "VTVendingCharacter.generated.h"

class AController;
class AVTTower;
class UAnimMontage;
class UAnimSequence;
class UMaterialInterface;
class UPointLightComponent;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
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
    float TraceEnd = 155.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attack", meta=(ClampMin="1"))
    float TraceRadius = 50.f;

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
    // Rooted from the swing to just past the hit: no walking, no turning. The recovery after it only slows the walk.
    bool IsAttackLocked() const;
    void StopForResult();
    void MakePracticeDummy();
    bool IsPracticeDummy() const { return bPracticeDummy; }
    /** Tutorial: the practice dummy swings at Target, and a moment later the punch lands. True if it was blocked. No damage. */
    void StartPracticePunch(AVTVendingCharacter* Target);
    bool LandPracticePunch(AVTVendingCharacter* Target);
    bool IsHookPulling() const { return bHookPulling; }
    /** Picking a tower spot (AVTGhostPawn): moves like in the fight, but cannot hit anyone, and only its owner may see or hear it. */
    virtual bool IsExplorer() const { return false; }
    /** An explorer whose tower fell: it roams the fight unseen instead of picking a spot. */
    virtual bool IsSpectating() const { return false; }
    /** Whether this machine shows and plays this character's effects. */
    bool ShowsEffectsHere() const;

    // ---- HP, knock-down, death (server applies, HUD reads) ----
    float GetHealth() const { return Health; }
    float GetMaxHealth() const { return MaxHealth; }
    bool IsDead() const { return bDead; }
    bool IsKnockedDown() const;
    /** Server: damage from any hit. bKnockDown throws the target back onto the floor (skills). */
    void ApplyFighterDamage(float Amount, AVTVendingCharacter* Source, bool bKnockDown, const FVector& Push);
    /** Seconds until skill 0 dash, 1 throw, 2 hook is ready (0 = ready). */
    float GetSkillCooldownLeft(int32 Skill) const;
    /** Full cooldown of a skill (0 dash, 1 throw, 2 hook), for the HUD's cooldown fill. */
    float GetSkillCooldown(int32 Skill) const { return Skill == 0 ? DashCooldown : Skill == 1 ? ThrowCooldown : HookCooldown; }
    /** Emote playing now: 1-4, or 0 for none. */
    uint8 GetEmoteIndex() const { return EmoteIndex; }
    float GetRespawnLeft() const;
    /** Server, from the grappling hook. */
    void OnHookHit(const FVector& Point, AActor* Target);
    void OnHookMissed();
    /** Local view: one of my hits landed (a fighter or a tower item). Shakes my camera a little; Strength ~0.4..1.2. */
    void PlayHitConfirmShake(float Strength);

protected:
    /** What the crosshair is on. */
    FVector GetAimPoint() const;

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

    // ---- HP ----
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat|HP") float MaxHealth = 100.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat|HP") float RespawnDelay = 5.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Combat|HP") float KnockDownRate = 1.8f;

    // ---- skills: LeftShift dash, E throw, Q hook ----
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float DashCooldown = 5.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float DashDuration = 0.6f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float DashSpeed = 2300.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float DashTurnRate = 260.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float DashDamage = 15.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float ThrowCooldown = 5.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float ThrowRate = 1.6f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float ThrowRelease = 0.93f;   // seconds into A_VT_Throw
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float ThrowDamage = 15.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float HookCooldown = 5.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Skill") float HookPullSpeed = 2400.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> KnockDownAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> DieAnim;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Art|Anim") TObjectPtr<UAnimSequence> ThrowAnim;

    UPROPERTY(VisibleAnywhere, Category="VT|Skill")
    TObjectPtr<UStaticMeshComponent> DashAura;

private:
    friend class UVTAnimNotify_Hit;
    friend class FVTPracticeDummyTest;
    friend class FVTPracticeStackTest;
    friend class FVTGhostAnchorTest;
    friend class FVTCombatFallbackTest;
    friend class FVTCharacterMotionTest;
    friend class UVTVendingMovementComponent;
    friend class AVTThrownItem;
    friend class AVTGrappleHook;
    friend class AVTBotController;
    friend class AVTTutorial;
    friend class FVTBotMoveTest;
    friend class FVTThreeWayLastStandingTest;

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

    // Hit confirm: the server tells the attacker's own machine that the hit landed, and its camera shakes.
    UFUNCTION(Client, Unreliable)
    void ClientHitConfirm(float Strength);
    double ShakeStart = 0.0;     // real time, so hit stop and slow motion do not stretch it
    float ShakeDuration = 0.f;
    float ShakeStrength = 0.f;
    float ShakeSeed = 0.f;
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

    /** The human or AI in control, while it may act; null otherwise. */
    AController* GetFightController() const;
    const FVTAttackSettings* GetAttackSettings(EVTAttackType AttackType) const;
    void HandleAttackNotify(const USkeletalMeshComponent* Mesh, int32 MontageInstanceId);
    void HandleAttackMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId);
    void CancelPendingHit();
    void ResolvePendingHit();
    void DoHitTrace(const FVTAttackSettings& Attack, AController* Attacker);

    TWeakObjectPtr<AController> PendingAttacker;
    EVTAttackType PendingAttack = EVTAttackType::Punch;
    int32 PendingMontageInstanceId = INDEX_NONE;
    FTimerHandle FallbackHitTimer;
    double NextPunchTime = 0.0;
    double NextKickTime = 0.0;
    double NextFootstepTime = 0.0;

    double AttackLockUntil = 0.0;

    // ---- HP ----
    UPROPERTY(Replicated)
    float Health = 100.f;
    UPROPERTY(Replicated)
    bool bDead = false;
    double KnockDownUntil = 0.0;
    FTimerHandle RespawnTimer;
    double DiedAt = 0.0;   // this machine's clock, for the respawn countdown
    UFUNCTION(NetMulticast, Reliable)
    void MulticastKnockDown(FVector_NetQuantizeNormal PushDir);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastDie(bool bPopup);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastRespawn(FVector_NetQuantize Location, float Yaw);
    void Respawn();

    // ---- skills ----
    void DashPressed();
    void ThrowPressed();
    void HookPressed();

    // ---- emotes (keys 1-4): loop until any action other than moving; moving slides the pose along
    void EmotePressed(int32 Emote);
    void Emote1Pressed() { EmotePressed(1); }
    void Emote2Pressed() { EmotePressed(2); }
    void Emote3Pressed() { EmotePressed(3); }
    void Emote4Pressed() { EmotePressed(4); }
    bool CanEmote() const;
    /** Ends the emote here and, from the owning client, on the server too. */
    void StopEmote();
    UFUNCTION(Server, Reliable)
    void ServerEmote(uint8 Emote);
    /** 0 = none, 1-4 = the emote playing */
    UPROPERTY(Replicated)
    uint8 EmoteIndex = 0;
    /** A_VT_Emote1..4 */
    UPROPERTY(EditDefaultsOnly, Category="VT|Art|Anim") TArray<TObjectPtr<UAnimSequence>> EmoteAnims;
    void TrySkill(uint8 Skill);
    bool CanUseSkill() const;
    /** Server: one of my skills hit a tower item. Damages the top item; false for my own tower. */
    bool HitTowerWithSkill(AVTTower* Tower, float Damage);
    void FaceAim(const FVector& AimPoint);
    void CancelSkills();
    void UpdateSkills(float DeltaSeconds);
    void EndDash();
    void EndHook();
    void SpawnThrownItem();
    UFUNCTION(Server, Reliable)
    void ServerSkill(uint8 Skill, FVector_NetQuantize AimPoint);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastSkill(uint8 Skill, FVector_NetQuantize AimPoint);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastEndDash();
    UFUNCTION(Server, Reliable)
    void ServerCancelHook();
    UFUNCTION(Client, Reliable)
    void ClientResetHookCooldown();
    UFUNCTION(Server, Reliable)
    void ServerReleaseThrow(FVector_NetQuantize AimPoint);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastHookState(bool bPull, FVector_NetQuantize Point, AActor* Target);

    bool bDashing = false;
    double DashUntil = 0.0;
    FVector DashDir = FVector::ForwardVector;
    double NextAfterimageTime = 0.0;
    int32 AfterimageIndex = 0;      // rainbow order
    TArray<FVector> StreakPoints;   // last trail point per streak, while dashing
    float BaseAcceleration = 2048.f;
    bool bHookPulling = false;
    FVector HookPoint = FVector::ZeroVector;
    TWeakObjectPtr<AActor> HookTarget;
    double HookUntil = 0.0;
    UPROPERTY(Transient)
    TObjectPtr<AActor> HookActor;
    FVector PendingThrowAim = FVector::ZeroVector;
    FTimerHandle ThrowTimer;
    double ThrowReleaseAt = 0.0;   // owning client: keeps turning to the crosshair until then
    bool bThrowPending = false;    // server: the item has not left the hand yet
    double NextDashTime = 0.0;
    double NextThrowTime = 0.0;
    double NextHookTime = 0.0;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> AuraMaterial;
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
