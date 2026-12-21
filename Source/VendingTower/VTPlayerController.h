#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "VTGameplayTypes.h"
#include "VTPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

UCLASS()
class VENDINGTOWER_API AVTPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="VT")
    void SetGameplayPhase(EVTPhase NewPhase);

    UFUNCTION(BlueprintPure, Category="VT")
    EVTPhase GetGameplayPhase() const { return GameplayPhase; }

    UFUNCTION(Client, Reliable)
    void ClientShowLandingGrade(EVTLandingGrade Grade);

    UFUNCTION(BlueprintImplementableEvent, Category="VT")
    void ReceiveLandingGrade(EVTLandingGrade Grade);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> MoveAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> LookAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> MouseLookAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> JumpAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> FlyUpDownAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> ConfirmAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> DropAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> PunchAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VT|Input")
    TObjectPtr<UInputAction> KickAction;

protected:
    virtual void PostInitializeComponents() override;
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(EditDefaultsOnly, Category="VT|Input")
    TMap<EVTPhase, TObjectPtr<UInputMappingContext>> PhaseMappings;

private:
    UPROPERTY(ReplicatedUsing=RefreshPhase)
    EVTPhase GameplayPhase = EVTPhase::WaitingForPlayers;

    UFUNCTION()
    void RefreshPhase();
};
