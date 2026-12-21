#include "VTPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"

void AVTPlayerController::BeginPlay()
{
    Super::BeginPlay();
    RefreshPhase();
}

void AVTPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTPlayerController, GameplayPhase);
}

void AVTPlayerController::SetGameplayPhase(EVTPhase NewPhase)
{
    if (!HasAuthority()) return;
    GameplayPhase = NewPhase;
    RefreshPhase();
}

void AVTPlayerController::RefreshPhase()
{
    if (GameplayPhase == EVTPhase::Result)
    {
        if (ACharacter* CharacterPawn = Cast<ACharacter>(GetPawn()))
        {
            CharacterPawn->GetCharacterMovement()->DisableMovement();
        }
    }
    if (!IsLocalController() || !GetLocalPlayer()) return;
    auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
    if (!Input) return;
    Input->ClearAllMappings();
    if (GameplayPhase == EVTPhase::Result || GameplayPhase == EVTPhase::WaitingForPlayers) return;
    if (UInputMappingContext* Context = PhaseMappings.FindRef(GameplayPhase).Get())
    {
        Input->AddMappingContext(Context, 0);
    }
}

void AVTPlayerController::ClientShowLandingGrade_Implementation(EVTLandingGrade Grade)
{
    ReceiveLandingGrade(Grade);
}
