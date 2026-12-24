#include "VTPlayerController.h"

void AVTPlayerController::MarkTowerHit(AActor* Tower)
{
	if (!Tower) return;
	if (IsLocalController())
	{
		HitTowers.Add(Tower, GetWorld()->GetTimeSeconds());
		return;
	}
	// remote player: tell them, at most a few times a second per tower
	const double Now = GetWorld()->GetTimeSeconds();
	if (LastTowerHitTarget.Get() != Tower || Now - LastTowerHitSent > 0.5)
	{
		LastTowerHitTarget = Tower;
		LastTowerHitSent = Now;
		ClientMarkTowerHit(Tower);
	}
}

void AVTPlayerController::ClientMarkTowerHit_Implementation(AActor* Tower)
{
	if (Tower) HitTowers.Add(Tower, GetWorld()->GetTimeSeconds());
}

bool AVTPlayerController::HasHitTower(const AActor* Tower) const
{
	const double* When = HitTowers.Find(Tower);
	return When && GetWorld()->GetTimeSeconds() - *When < TowerHPShowSeconds;
}

#include "Blueprint/UserWidget.h"
#include "Combat/VTVendingCharacter.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Pawns/VTCranePawn.h"
#include "Items/VTTower.h"
#include "Items/VTStackItem.h"
#include "VTPlayerState.h"
#include "EngineUtils.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "VTAudio.h"
#include "VTGameMode.h"
#include "VTGameState.h"
#include "VTHUDWidget.h"
#include "VTLoadingSubsystem.h"
#include "VTMenuNav.h"
#include "VTPauseMenuWidget.h"
#include "TimerManager.h"
#include "VTResultWidget.h"
#include "VTTowerReveal.h"
#include "VTTutorial.h"
#include "VTWidgetUtils.h"
#include "VTRoomWidget.h"
#include "VTSessionSubsystem.h"

void AVTPlayerController::UpdateHiddenComponents(const FVector& ViewLocation,
	TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);

	AVTCranePawn* Crane = Cast<AVTCranePawn>(GetPawn());
	if (GetLocalPlayer() && GameplayPhase == EVTMatchPhase::Stack && Crane && GetViewTarget() == Crane)
	{
		Crane->AppendDropOccluders(ViewLocation, HiddenComponents);
	}

	// while stacking, nobody sees anyone else's tower, the cans on it or in the air, or their crane;
	// it all shows again when the fight starts
	if (GetLocalPlayer() && GameplayPhase == EVTMatchPhase::Stack)
	{
		const AVTPlayerState* MyState = GetPlayerState<AVTPlayerState>();
		const AActor* MyTower = MyState ? MyState->Tower.Get() : nullptr;
		const auto HideActor = [&HiddenComponents](const AActor* Actor)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims;
			Actor->GetComponents(Prims);
			for (const UPrimitiveComponent* Prim : Prims)
			{
				if (Prim->IsRegistered())
				{
					HiddenComponents.Add(Prim->GetPrimitiveSceneId());
				}
			}
		};
		for (TActorIterator<AVTTower> It(GetWorld()); It; ++It)
		{
			if (*It == MyTower || It->GetOwner() == this)
			{
				continue;
			}
			HideActor(*It);
		}
		// cans on someone else's tower, falling onto it or missing it (spawned with that tower as owner, also on clients)
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			const AVTTower* ItemTower = Cast<AVTTower>(It->GetOwner());
			if (ItemTower && ItemTower != MyTower && ItemTower->GetOwner() != this)
			{
				HideActor(*It);
			}
		}
		for (TActorIterator<AVTCranePawn> It(GetWorld()); It; ++It)
		{
			if (*It != GetPawn())
			{
				HideActor(*It);
			}
		}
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
	for (auto* Action : { &ConfirmAction, &DropAction, &JumpAction, &PunchAction, &KickAction, &GuardAction, &DashAction, &ThrowAction, &HookAction })
	{
		EnsureAction(*Action, EInputActionValueType::Boolean);
	}
	EmoteActions.SetNum(4);
	for (TObjectPtr<UInputAction>& Action : EmoteActions)
	{
		EnsureAction(Action, EInputActionValueType::Boolean);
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
			Context->MapKey(DropAction, EKeys::Gamepad_FaceButton_Bottom);
			Context->MapKey(DropAction, EKeys::Gamepad_RightTrigger);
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

		// 게임패드: 왼쪽 스틱 이동, 오른쪽 스틱 시점 (끝까지 밀면 1초에 약 200도)
		auto MapStick = [this, Context](UInputAction* Action, FKey Key, bool bVertical, bool bLook)
		{
			auto& Mapping = Context->MapKey(Action, Key);
			UInputModifierDeadZone* DeadZone = NewObject<UInputModifierDeadZone>(Context);
			DeadZone->Type = EDeadZoneType::Axial;
			DeadZone->LowerThreshold = 0.2f;
			Mapping.Modifiers.Add(DeadZone);
			if (bLook)
			{
				UInputModifierResponseCurveExponential* Curve = NewObject<UInputModifierResponseCurveExponential>(Context);
				Curve->CurveExponent = FVector(1.7);
				Mapping.Modifiers.Add(Curve);
				if (bVertical) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
			}
			if (bVertical) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
			if (bLook)
			{
				UInputModifierScalar* Speed = NewObject<UInputModifierScalar>(Context);
				Speed->Scalar = FVector(80.0, 50.0, 1.0);
				Mapping.Modifiers.Add(Speed);
				Mapping.Modifiers.Add(NewObject<UInputModifierScaleByDeltaTime>(Context));
				Mapping.Modifiers.Add(MouseLookScale);
			}
		};
		MapStick(MoveAction, EKeys::Gamepad_LeftX, false, false);
		MapStick(MoveAction, EKeys::Gamepad_LeftY, true, false);
		MapStick(MouseLookAction, EKeys::Gamepad_RightX, false, true);
		MapStick(MouseLookAction, EKeys::Gamepad_RightY, true, true);
		Context->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
		Context->MapKey(DashAction, EKeys::Gamepad_FaceButton_Right);
		Context->MapKey(HookAction, EKeys::Gamepad_LeftShoulder);
		if (Phase == EVTMatchPhase::Explore)
		{
			Context->MapKey(ConfirmAction, EKeys::LeftMouseButton);
			Context->MapKey(ConfirmAction, EKeys::Gamepad_RightTrigger);
			// 이동은 싸움 단계와 같다: 점프·돌진·갈고리
			Context->MapKey(JumpAction, EKeys::SpaceBar);
			Context->MapKey(DashAction, EKeys::LeftShift);
			Context->MapKey(HookAction, EKeys::Q);
		}
		else
		{
			Context->MapKey(JumpAction, EKeys::SpaceBar);
			Context->MapKey(PunchAction, EKeys::LeftMouseButton);
			Context->MapKey(GuardAction, EKeys::RightMouseButton);
			Context->MapKey(DashAction, EKeys::LeftShift);
			Context->MapKey(ThrowAction, EKeys::E);
			Context->MapKey(HookAction, EKeys::Q);
			// 조준하는 오른손 엄지를 떼지 않게 공격·가드·던지기는 방아쇠 쪽에 둔다
			Context->MapKey(PunchAction, EKeys::Gamepad_RightTrigger);
			Context->MapKey(PunchAction, EKeys::Gamepad_FaceButton_Left);
			Context->MapKey(GuardAction, EKeys::Gamepad_LeftTrigger);
			Context->MapKey(ThrowAction, EKeys::Gamepad_RightShoulder);
			const FKey PadEmotes[] = { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left };
			const FKey EmoteKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
			for (int32 i = 0; i < EmoteActions.Num(); ++i)
			{
				Context->MapKey(EmoteActions[i], EmoteKeys[i]);
				Context->MapKey(EmoteActions[i], PadEmotes[i]);
			}
		}
	}
}

void AVTPlayerController::BeginPlay()
{
	Super::BeginPlay();
	RefreshPhase();

	if (IsLocalController())
	{
		if (const UVTMenuNavSubsystem* Nav = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTMenuNavSubsystem>() : nullptr)
		{
			bUsingGamepad = Nav->IsUsingGamepad();
		}
		EnsureWidgets();
		VTUserSettings::ApplyAudio(this);
		VTAudio::PlayAmbience(this, GetWorld()->GetMapName().EndsWith(TEXT("L_Arena_Subway")) ? TEXT("AMB_VT_Subway") : TEXT("AMB_VT_Arena"), 0.18f);

		const AVTGameState* GS = GetWorld() ? GetWorld()->GetGameState<AVTGameState>() : nullptr;
		const EVTMatchPhase InitialPhase = GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;
		HandlePhaseChanged(InitialPhase);
		if (InitialPhase == EVTMatchPhase::WaitingForPlayers)
		{
			VTAudio::PlayBGM(this, TEXT("BGM_VT_Menu"), 0.31f);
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
			HUDWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (!RoomWidget)
	{
		const TSubclassOf<UVTRoomWidget> Class = RoomWidgetClass ? RoomWidgetClass : TSubclassOf<UVTRoomWidget>(UVTRoomWidget::StaticClass());
		RoomWidget = CreateWidget<UVTRoomWidget>(this, Class);
		if (RoomWidget)
		{
			RoomWidget->AddToViewport(5);
			RoomWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (!ResultWidget)
	{
		const TSubclassOf<UVTResultWidget> Class = ResultWidgetClass ? ResultWidgetClass : TSubclassOf<UVTResultWidget>(UVTResultWidget::StaticClass());
		ResultWidget = CreateWidget<UVTResultWidget>(this, Class);
		if (ResultWidget)
		{
			ResultWidget->AddToViewport(15);
			ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void AVTPlayerController::HandlePhaseChanged(EVTMatchPhase NewPhase)
{
	const EVTMatchPhase PrevPhase = GameplayPhase;
	GameplayPhase = NewPhase;
	EnsureWidgets();

	if (IsLocalController())
	{
		if (PrevPhase != NewPhase)
		{
			UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr;
			switch (NewPhase)
			{
			case EVTMatchPhase::Explore:
				if (Loading && PrevPhase == EVTMatchPhase::WaitingForPlayers)
				{
					Loading->BeginMatchStartTransition(NSLOCTEXT("VTLoading", "StartingMatch", "매치 시작 준비 중..."));
				}
				else if (Loading && PrevPhase == EVTMatchPhase::Result)
				{
					Loading->TriggerCameraCutFade(0.34f);   // 다음 판
				}
				VTAudio::Play2D(this, PrevPhase == EVTMatchPhase::WaitingForPlayers ? TEXT("SFX_VT_MatchFound") : TEXT("SFX_VT_PhaseChange"), 0.85f);
				VTAudio::PlayBGM(this, TEXT("BGM_VT_Explore"), 0.38f);
				break;
			case EVTMatchPhase::Stack:
				if (Loading)
				{
					Loading->TriggerCameraCutFade(0.28f);
				}
				VTAudio::Play2D(this, TEXT("SFX_VT_PhaseChange"), 0.85f);
				VTAudio::PlayBGM(this, TEXT("BGM_VT_Stack"), 0.41f);
				break;
			case EVTMatchPhase::Fight:
				if (Loading)
				{
					Loading->TriggerCameraCutFade(0.30f);
				}
				VTAudio::Play2D(this, TEXT("SFX_VT_PhaseChange"), 0.90f);
				VTAudio::PlayBGM(this, TEXT("BGM_VT_Fight"), 0.38f);
				break;
			case EVTMatchPhase::WaitingForPlayers:
				if (Loading && PrevPhase == EVTMatchPhase::Result)
				{
					Loading->TriggerCameraCutFade(0.34f);
				}
				VTAudio::PlayBGM(this, TEXT("BGM_VT_Menu"), 0.31f);
				break;
			case EVTMatchPhase::Result:
			default:
				VTAudio::StopBGM(this, 0.35f);
				break;
			}
		}
	}

	if (NewPhase == EVTMatchPhase::WaitingForPlayers && bPauseMenuOpen)
	{
		if (PauseMenu)
		{
			PauseMenu->RemoveFromParent();
		}
		bPauseMenuOpen = false;
	}

	if (RoomWidget)
	{
		if (NewPhase == EVTMatchPhase::WaitingForPlayers)
		{
			RoomWidget->RefreshRoom();
			RoomWidget->SetVisibility(ESlateVisibility::Visible);
		}
		else
		{
			RoomWidget->CloseSettingsMenu();
			RoomWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (HUDWidget)
	{
		const bool bShowHUD = (NewPhase == EVTMatchPhase::Explore || NewPhase == EVTMatchPhase::Stack || NewPhase == EVTMatchPhase::Fight);
		HUDWidget->SetVisibility(bShowHUD ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowHUD)
		{
			HUDWidget->HandlePhaseChanged(NewPhase);
		}
	}

	if (ResultWidget)
	{
		if (NewPhase != EVTMatchPhase::Result)
		{
			EndResult();
		}
		else if (PrevPhase != EVTMatchPhase::Result)
		{
			BeginResult();
		}
	}

	RefreshPhase();
	UpdateInputMode();
	OnPhaseChanged(NewPhase);
}

void AVTPlayerController::BeginResult()
{
	EndResult();
	const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->TriggerCameraCutFade(0.30f);
	}
	TowerReveal = AVTTowerReveal::Begin(this);   // 먼저 상대 탑 자리, 그다음 승패와 순위
	if (!TowerReveal || !TowerReveal->GetWidget())
	{
		ShowResultBoard();
		return;
	}
	VTAudio::Play2D(this, TEXT("SFX_VT_PhaseChange"), 0.90f);   // 승패 소리는 순위표와 함께 난다
	TowerReveal->GetWidget()->OnSkip.BindUObject(this, &AVTPlayerController::ShowResultBoard);
	GetWorldTimerManager().SetTimer(ResultTimer, this, &AVTPlayerController::ShowResultBoard, AVTTowerReveal::GetSeconds(*GS), false);
}

void AVTPlayerController::ShowResultBoard()
{
	if (bResultShown || GameplayPhase != EVTMatchPhase::Result || !ResultWidget)
	{
		return;
	}
	bResultShown = true;
	GetWorldTimerManager().ClearTimer(ResultTimer);
	if (TowerReveal)
	{
		TowerReveal->HideLabels();
	}
	const AVTGameState* GS = GetWorld()->GetGameState<AVTGameState>();
	VTAudio::Play2D(this, !GS || !GS->WinnerPlayerState ? TEXT("SFX_VT_Draw")
		: GS->WinnerPlayerState == PlayerState ? TEXT("SFX_VT_Win") : TEXT("SFX_VT_Lose"), 0.85f);
	ResultWidget->ShowResult();
	ResultWidget->SetVisibility(ESlateVisibility::Visible);
	UpdateInputMode();
}

void AVTPlayerController::EndResult()
{
	bResultShown = false;
	GetWorldTimerManager().ClearTimer(ResultTimer);
	if (TowerReveal)
	{
		TowerReveal->Destroy();
		TowerReveal = nullptr;
	}
	if (ResultWidget)
	{
		ResultWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void AVTPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	if (IsLocalController())
	{
		// 클라에서 OnRep_CurrentPhase 와 ClientRestart 도착 순서가 어긋나도 입력 매핑과 시점 캡처를 복구한다
		RefreshPhase();
		UpdateInputMode();
	}
}

void AVTPlayerController::RestoreGameplayInputMode()
{
	if (!IsLocalController() || bPauseMenuOpen)
	{
		return;
	}
	if (GameplayPhase == EVTMatchPhase::WaitingForPlayers || GameplayPhase == EVTMatchPhase::Result)
	{
		return;
	}
	UpdateInputMode();
}

void AVTPlayerController::UpdateInputMode()
{
	if (!IsLocalController())
	{
		return;
	}

	UUserWidget* FocusTarget = nullptr;
	if (bPauseMenuOpen && PauseMenu)
	{
		FocusTarget = PauseMenu;
	}
	else if (bTutorialMenu && TutorialWidget)
	{
		FocusTarget = TutorialWidget;
	}
	else if (GameplayPhase == EVTMatchPhase::WaitingForPlayers && RoomWidget)
	{
		FocusTarget = RoomWidget;
	}
	else if (GameplayPhase == EVTMatchPhase::Result && ResultWidget)
	{
		FocusTarget = bResultShown || !TowerReveal ? static_cast<UUserWidget*>(ResultWidget) : TowerReveal->GetWidget();
	}

	if (FocusTarget)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(FocusTarget->TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		SetShowMouseCursor(true);
	}
	else
	{
		ResetIgnoreInputFlags();
		SetShowMouseCursor(false);

		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);
		SetInputMode(Mode);

		if (UGameViewportClient* ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			ViewportClient->SetIgnoreInput(false);
			ViewportClient->SetMouseLockMode(EMouseLockMode::LockOnCapture);
			ViewportClient->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);

			if (TSharedPtr<SViewport> ViewportWidget = ViewportClient->GetGameViewportWidget())
			{
				const TSharedPtr<SWindow> Window = ViewportClient->GetWindow();
				if (Window.IsValid() && Window->IsActive())
				{
					if (ULocalPlayer* LP = GetLocalPlayer())
					{
						FReply& SlateOps = LP->GetSlateOperations();
						const TSharedRef<SViewport> ViewportRef = ViewportWidget.ToSharedRef();
						SlateOps.UseHighPrecisionMouseMovement(ViewportRef);
						SlateOps.SetUserFocus(ViewportRef);
						SlateOps.LockMouseToWidget(ViewportRef);
						SlateOps.CaptureMouse(ViewportRef);
					}
				}
			}
		}
	}
}

void AVTPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (AVTGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AVTGameMode>() : nullptr)
	{
		GM->SetPlayerReady(this, bReady);
	}
}

void AVTPlayerController::ServerRequestStartMatch_Implementation()
{
	if (AVTGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AVTGameMode>() : nullptr)
	{
		GM->RequestStartMatch(this);
	}
}

void AVTPlayerController::ServerStepRoomTime_Implementation(uint8 Which, bool bUp)
{
	if (AVTGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AVTGameMode>() : nullptr)
	{
		GM->RequestStepRoomTime(this, Which, bUp ? 1 : -1);
	}
}

void AVTPlayerController::ServerRequestReturnToRoom_Implementation()
{
	if (AVTGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AVTGameMode>() : nullptr)
	{
		GM->RequestReturnToRoom(this);
	}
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
	VTAudio::Play2D(this, VTAudio::LandingGradeSound(Grade), 0.9f);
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

void AVTPlayerController::RefreshPhase(bool bKeepHeldKeys)
{
	if (GameplayPhase == EVTMatchPhase::Result)
	{
		if (AVTVendingCharacter* CharacterPawn = Cast<AVTVendingCharacter>(GetPawn()))
		{
			CharacterPawn->StopForResult();
		}
		else if (ACharacter* OtherCharacter = Cast<ACharacter>(GetPawn()))
		{
			OtherCharacter->GetCharacterMovement()->DisableMovement();
		}
	}
	if (!IsLocalController() || !GetLocalPlayer()) return;
	auto* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!Input) return;
	Input->ClearAllMappings();
	if (bPauseMenuOpen || bTutorialMenu) return; // ESC 메뉴가 열려 있으면 캐릭터 입력을 막는다
	if (GameplayPhase == EVTMatchPhase::Result || GameplayPhase == EVTMatchPhase::WaitingForPlayers) return;
	if (UInputMappingContext* Context = PhaseMappings.FindRef(GameplayPhase).Get())
	{
		if (!OnlyActions.IsEmpty())
		{
			OnlyMapping = NewObject<UInputMappingContext>(this);
			for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
			{
				if (OnlyActions.Contains(Mapping.Action.Get()))
				{
					OnlyMapping->MapKey(Mapping.Action, Mapping.Key).Modifiers = Mapping.Modifiers;
				}
			}
			Context = OnlyMapping;
		}
		FModifyContextOptions Options;
		Options.bIgnoreAllPressedKeysUntilRelease = !bKeepHeldKeys;
		Input->AddMappingContext(Context, 0, Options);
	}
}

void AVTPlayerController::SetOnlyActions(const TArray<UInputAction*>& Actions)
{
	OnlyActions.Reset();
	for (UInputAction* Action : Actions) OnlyActions.Add(Action);
	// 풀릴 때는 누르고 있는 키(가드, 이동)가 그대로 이어진다
	RefreshPhase(OnlyActions.IsEmpty());
}

bool AVTPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	const bool bPressed = Params.Event == IE_Pressed || (Params.Event == IE_Axis && FMath::Abs(Params.AmountDepressed) > 0.4f);
	if (bPressed) bUsingGamepad = Params.Key.IsGamepadKey();
	return Super::InputKey(Params);
}

TArray<FText> AVTPlayerController::GetKeyNames(const TArray<UInputAction*>& Actions) const
{
	TArray<FText> Names;
	for (const UInputAction* Action : Actions)
	{
		if (Action == MoveAction && !bUsingGamepad)
		{
			for (const FKey& Key : { EKeys::W, EKeys::A, EKeys::S, EKeys::D }) Names.Add(VTWidgetUtils::GetKeyName(Key));
			continue;
		}
		const FKey Key = FindKey(Action, bUsingGamepad);
		if (Key.IsValid()) Names.Add(VTWidgetUtils::GetKeyName(Key));
	}
	return Names;
}

FKey AVTPlayerController::FindKey(const UInputAction* Action, bool bGamepad) const
{
	if (Action == MoveAction) return bGamepad ? EKeys::Gamepad_LeftY : EKeys::W;
	if (const UInputMappingContext* Context = PhaseMappings.FindRef(GameplayPhase).Get())
	{
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Action == Action && Mapping.Key.IsGamepadKey() == bGamepad) return Mapping.Key;
		}
	}
	return EKeys::Invalid;
}

void AVTPlayerController::ShowTutorialMenu()
{
	bTutorialMenu = true;
	RefreshPhase();
	UpdateInputMode();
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
	// 대기실과 결과 화면에는 자체 설정/나가기 버튼이 있으므로 일시정지 창을 겹치지 않는다
	if (GameplayPhase == EVTMatchPhase::WaitingForPlayers || GameplayPhase == EVTMatchPhase::Result || bTutorialMenu)
	{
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
	RefreshPhase();
	UpdateInputMode();
	VTAudio::Play2D(this, TEXT("SFX_VT_PauseOpen"), 0.7f);
}

void AVTPlayerController::ClosePauseMenu()
{
	const bool bWasOpen = bPauseMenuOpen;
	if (PauseMenu)
	{
		PauseMenu->RemoveFromParent();
	}
	bPauseMenuOpen = false;
	if (IsLocalController())
	{
		RefreshPhase();
		UpdateInputMode();
		if (bWasOpen)
		{
			VTAudio::Play2D(this, TEXT("SFX_VT_PauseClose"), 0.7f);
		}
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
