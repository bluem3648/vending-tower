#include "VTPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"
#include "Net/UnrealNetwork.h"

void AVTPlayerController::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // Pawn bindings can be installed before BeginPlay. Keep designer assets when present.
    auto EnsureAction = [this](TObjectPtr<UInputAction>& Action, EInputActionValueType Type)
    {
        if (!Action)
        {
            Action = NewObject<UInputAction>(this);
            Action->ValueType = Type;
        }
    };
    EnsureAction(MoveAction, EInputActionValueType::Axis2D);
    EnsureAction(MouseLookAction, EInputActionValueType::Axis2D);
    EnsureAction(FlyUpDownAction, EInputActionValueType::Axis1D);
    for (auto* Action : { &ConfirmAction, &DropAction, &JumpAction, &PunchAction, &KickAction })
    {
        EnsureAction(*Action, EInputActionValueType::Boolean);
    }

    for (EVTPhase Phase : { EVTPhase::Explore, EVTPhase::Stack, EVTPhase::Fight })
    {
        if (PhaseMappings.FindRef(Phase)) continue;
        UInputMappingContext* Context = NewObject<UInputMappingContext>(this);
        PhaseMappings.Add(Phase, Context);
        if (Phase == EVTPhase::Stack)
        {
            Context->MapKey(DropAction, EKeys::LeftMouseButton);
            Context->MapKey(DropAction, EKeys::SpaceBar);
            continue;
        }

        auto MapAxis = [Context](UInputAction* Action, FKey Key, bool bVertical, bool bNegative)
        {
            auto& Mapping = Context->MapKey(Action, Key);
            if (bNegative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
            if (bVertical) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
        };
        MapAxis(MoveAction, EKeys::W, true, false);
        MapAxis(MoveAction, EKeys::S, true, true);
        MapAxis(MoveAction, EKeys::D, false, false);
        MapAxis(MoveAction, EKeys::A, false, true);
        MapAxis(MouseLookAction, EKeys::MouseX, false, false);
        MapAxis(MouseLookAction, EKeys::MouseY, true, true);
        if (Phase == EVTPhase::Explore)
        {
            Context->MapKey(ConfirmAction, EKeys::LeftMouseButton);
            MapAxis(FlyUpDownAction, EKeys::SpaceBar, false, false);
            MapAxis(FlyUpDownAction, EKeys::LeftControl, false, true);
        }
        else
        {
            Context->MapKey(JumpAction, EKeys::SpaceBar);
            Context->MapKey(PunchAction, EKeys::LeftMouseButton);
            Context->MapKey(KickAction, EKeys::RightMouseButton);
        }
    }
}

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
