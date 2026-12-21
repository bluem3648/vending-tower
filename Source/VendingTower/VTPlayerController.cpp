#include "VTPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "VTGameState.h"
#include "VTHUDWidget.h"
#include "VTResultWidget.h"
#include "VTSessionSubsystem.h"
#include "VTPauseMenuWidget.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Pawns/VTCranePawn.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"

void AVTPlayerController::UpdateHiddenComponents(const FVector& ViewLocation,
    TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);

    AVTCranePawn* Crane = Cast<AVTCranePawn>(GetPawn());
    if (GetLocalPlayer() && GameplayPhase == EVTMatchPhase::Stack && Crane && GetViewTarget() == Crane)
    {
        Crane->AppendDropOccluders(ViewLocation, HiddenComponents);
    }
}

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

    MouseLookScale = NewObject<UInputModifierScalar>(this);
    MouseLookScale->Scalar = FVector(VTUserSettings::GetMouseSensitivity());

    for (EVTMatchPhase Phase : { EVTMatchPhase::Explore, EVTMatchPhase::Stack, EVTMatchPhase::Fight })
    {
        if (PhaseMappings.FindRef(Phase)) continue;
        UInputMappingContext* Context = NewObject<UInputMappingContext>(this);
        PhaseMappings.Add(Phase, Context);
        if (Phase == EVTMatchPhase::Stack)
        {
            Context->MapKey(DropAction, EKeys::LeftMouseButton);
            Context->MapKey(DropAction, EKeys::SpaceBar);
            continue;
        }

        auto MapAxis = [this, Context](UInputAction* Action, FKey Key, bool bVertical, bool bNegative)
        {
            auto& Mapping = Context->MapKey(Action, Key);
            if (bNegative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
            if (bVertical) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
            if (Key == EKeys::MouseX || Key == EKeys::MouseY) Mapping.Modifiers.Add(MouseLookScale);
        };
        MapAxis(MoveAction, EKeys::W, true, false);
        MapAxis(MoveAction, EKeys::S, true, true);
        MapAxis(MoveAction, EKeys::D, false, false);
        MapAxis(MoveAction, EKeys::A, false, true);
        MapAxis(MouseLookAction, EKeys::MouseX, false, false);
        MapAxis(MouseLookAction, EKeys::MouseY, true, true);
        if (Phase == EVTMatchPhase::Explore)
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

	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
		EnsureWidgets();
		VTUserSettings::ApplyAudio(this);

		// 늦게 접속해 이미 단계가 진행 중이면 현재 단계로 맞춘다
		if (const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>())
		{
			if (GS->CurrentPhase != EVTMatchPhase::WaitingForPlayers)
			{
				HandlePhaseChanged(GS->CurrentPhase);
			}
		}
	}
}

void AVTPlayerController::EnsureWidgets()
{
	if (!IsLocalController() || !GetLocalPlayer())
	{
		return;
	}

	if (!HUDWidget)
	{
		const TSubclassOf<UVTHUDWidget> Class = HUDWidgetClass ? HUDWidgetClass : TSubclassOf<UVTHUDWidget>(UVTHUDWidget::StaticClass());
		HUDWidget = CreateWidget<UVTHUDWidget>(this, Class);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport(0);
		}
	}

	if (!ResultWidget)
	{
		const TSubclassOf<UVTResultWidget> Class = ResultWidgetClass ? ResultWidgetClass : TSubclassOf<UVTResultWidget>(UVTResultWidget::StaticClass());
		ResultWidget = CreateWidget<UVTResultWidget>(this, Class);
		if (ResultWidget)
		{
			ResultWidget->AddToViewport(10);
			ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void AVTPlayerController::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	GameplayPhase = NewPhase;
	RefreshPhase();
	EnsureWidgets();

	if (HUDWidget)
	{
		HUDWidget->HandlePhaseChanged(NewPhase);
	}
	if (ResultWidget)
	{
		if (NewPhase == EVTMatchPhase::Result)
		{
			ResultWidget->ShowResult();
			ResultWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	OnPhaseChanged(NewPhase);
}

void AVTPlayerController::ShowLandingGrade(EVTLandingGrade Grade)
{
	if (IsLocalController())
	{
		ShowLandingGradeLocal(Grade);
	}
	else
	{
		ClientShowLandingGrade(Grade);
	}
}

void AVTPlayerController::ClientShowLandingGrade_Implementation(EVTLandingGrade Grade)
{
	ShowLandingGradeLocal(Grade);
	ReceiveLandingGrade(Grade);
}

void AVTPlayerController::ShowLandingGradeLocal(EVTLandingGrade Grade)
{
	EnsureWidgets();
	if (HUDWidget)
	{
		HUDWidget->ShowLandingGrade(Grade);
	}
}

void AVTPlayerController::ClientLeaveMatch_Implementation()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->LeaveMatch();
		}
	}
}

void AVTPlayerController::SetGameplayPhase(EVTMatchPhase NewPhase)
{
    if (!HasAuthority()) return;
    GameplayPhase = NewPhase;
    RefreshPhase();
}

void AVTPlayerController::RefreshPhase()
{
    if (GameplayPhase == EVTMatchPhase::Result)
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
    if (bPauseMenuOpen) return; // ESC 메뉴가 열려 있으면 캐릭터 입력을 막는다
    if (GameplayPhase == EVTMatchPhase::Result || GameplayPhase == EVTMatchPhase::WaitingForPlayers) return;
    if (UInputMappingContext* Context = PhaseMappings.FindRef(GameplayPhase).Get())
    {
        Input->AddMappingContext(Context, 0);
    }
}

// ------------------------------------------------------------------ ESC 메뉴

void AVTPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		// 에디터 PIE 에서는 ESC 가 플레이 중지라서 Tab 도 같이 받는다
		InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AVTPlayerController::TogglePauseMenu);
		InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AVTPlayerController::TogglePauseMenu);
		InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &AVTPlayerController::TogglePauseMenu);
	}
}

void AVTPlayerController::TogglePauseMenu()
{
	if (!IsLocalController())
	{
		return;
	}
	if (bPauseMenuOpen)
	{
		ClosePauseMenu();
		return;
	}

	if (!PauseMenu)
	{
		const TSubclassOf<UVTPauseMenuWidget> Class = PauseMenuClass ? PauseMenuClass : TSubclassOf<UVTPauseMenuWidget>(UVTPauseMenuWidget::StaticClass());
		PauseMenu = CreateWidget<UVTPauseMenuWidget>(this, Class);
	}
	if (!PauseMenu)
	{
		return;
	}
	bPauseMenuOpen = true;
	PauseMenu->SetSettingsOnly(false);
	PauseMenu->AddToViewport(50);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(PauseMenu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
	RefreshPhase();
}

void AVTPlayerController::ClosePauseMenu()
{
	if (PauseMenu)
	{
		PauseMenu->RemoveFromParent();
	}
	bPauseMenuOpen = false;
	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
		RefreshPhase();
	}
}

void AVTPlayerController::ApplyMouseSensitivity()
{
	if (MouseLookScale)
	{
		MouseLookScale->Scalar = FVector(VTUserSettings::GetMouseSensitivity());
	}
	// 매핑을 다시 넣어 새 배율이 바로 반영되게 한다
	RefreshPhase();
}
