#include "VTGameMode.h"
#include "VTHUD.h"
#include "AI/VTBotController.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Pawns/VTGhostPawn.h"
#include "Pawns/VTCranePawn.h"
#include "Combat/VTVendingCharacter.h"

#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/SpectatorPawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VTGameState.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTSessionSubsystem.h"
#include "VTTutorial.h"
#include "VTTowerAnchorProvider.h"
#include "VendingTower.h"

namespace
{
	const FVector PracticeDummySpot(-65, -420, 0);
}

AVTGameMode::AVTGameMode()
{
	GameStateClass = AVTGameState::StaticClass();
	PlayerStateClass = AVTPlayerState::StaticClass();
	PlayerControllerClass = AVTPlayerController::StaticClass();
	// 단계마다 폰을 직접 만들어 빙의시키므로 기본 폰은 없다
	DefaultPawnClass = nullptr;
	HUDClass = AVTHUD::StaticClass();
	GhostPawnClass = AVTGhostPawn::StaticClass();
	CranePawnClass = AVTCranePawn::StaticClass();
	TowerClass = AVTTower::StaticClass();
	CharacterClass = AVTVendingCharacter::StaticClass();
	BotControllerClass = AVTBotController::StaticClass();
	SpectatorClass = ASpectatorPawn::StaticClass();
}

void AVTGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			const FVTRoomCreateOptions& RoomOpts = Sessions->GetActiveRoomOptions();
			if (!RoomOpts.RoomName.IsEmpty())
			{
				RoomName = RoomOpts.RoomName;
			}
			bQuickMatch = RoomOpts.bQuickMatch;
		}
	}

	auto ReadOption = [&Options](const TCHAR* Key, float& Value)
	{
		if (UGameplayStatics::HasOption(Options, Key))
		{
			Value = FCString::Atof(*UGameplayStatics::ParseOption(Options, Key));
		}
	};
	ReadOption(TEXT("Explore"), ExploreDuration);
	ReadOption(TEXT("Stack"), StackDuration);
	ReadOption(TEXT("Fight"), FightDuration);
	ReadOption(TEXT("Result"), ResultDuration);

	if (UGameplayStatics::HasOption(Options, TEXT("Players")))
	{
		PlayersToStart = FMath::Max(1, FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("Players"))));
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Bots")))
	{
		BotCount = FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("Bots")));
	}
	if (UGameplayStatics::HasOption(Options, TEXT("BotLevel")))
	{
		BotLevel = static_cast<EVTBotLevel>(FMath::Clamp(FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("BotLevel"))), 0, 2));
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Wins")))
	{
		RoundsToWin = FMath::Clamp(FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("Wins"))), 1, 2);
	}
	bWatchBot = FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("WatchBot"))) != 0;
	BotCount = FMath::Clamp(BotCount, 0, PlayersToStart - 1);   // 사람 자리는 하나 이상
	if (UGameplayStatics::HasOption(Options, TEXT("AutoStart")))
	{
		bAutoStartWhenFull = FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("AutoStart"))) != 0;
	}
	bTutorial = FCString::Atoi(*UGameplayStatics::ParseOption(Options, TEXT("Tutorial"))) != 0;
	if (bTutorial)
	{
		PlayersToStart = 1;
		BotCount = 0;
		bAutoStartWhenFull = true;
		RoundsToWin = 1;
		ExploreDuration = StackDuration = FightDuration = AVTGameState::NoTimeLimit;
	}
}

void AVTGameMode::InitGameState()
{
	Super::InitGameState();

	if (AVTGameState* GS = GetVTGameState())
	{
		GS->BotCount = BotCount;
		GS->BotLevel = BotLevel;
		GS->RoundsToWin = RoundsToWin;
		GS->SetRoomInfo(RoomName, bQuickMatch, PlayersToStart, ExploreDuration, StackDuration, FightDuration, ResultDuration);
	}
}

AVTGameState* AVTGameMode::GetVTGameState() const
{
	return GetGameState<AVTGameState>();
}

EVTMatchPhase AVTGameMode::GetCurrentPhase() const
{
	const AVTGameState* GS = GetVTGameState();
	return GS ? GS->CurrentPhase : EVTMatchPhase::WaitingForPlayers;
}

TArray<AController*> AVTGameMode::GetMatchPlayers() const
{
	TArray<AController*> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			if (PC->PlayerState && !PC->PlayerState->IsOnlyASpectator())
			{
				Players.Add(PC);
			}
		}
	}
	for (TActorIterator<AVTBotController> It(GetWorld()); It; ++It)
	{
		if (!It->IsActorBeingDestroyed() && It->PlayerState)
		{
			Players.Add(*It);
		}
	}
	return Players;
}

bool AVTGameMode::IsHostController(const AController* PC) const
{
	if (!PC)
	{
		return false;
	}
	if (const AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>())
	{
		if (PS->bIsHost)
		{
			return true;
		}
	}
	const APlayerController* Human = Cast<APlayerController>(PC);   // AI 도 서버에서는 "로컬"이라 사람만
	return Human && Human->IsLocalController();
}

void AVTGameMode::SpawnBots()
{
	int32 Existing = 0;
	for (TActorIterator<AVTBotController> It(GetWorld()); It; ++It)
	{
		++Existing;
	}
	for (int32 Index = Existing; Index < BotCount && BotControllerClass; ++Index)
	{
		AVTBotController* Bot = GetWorld()->SpawnActor<AVTBotController>(BotControllerClass);
		AVTPlayerState* PS = Bot ? Bot->GetPlayerState<AVTPlayerState>() : nullptr;
		if (!PS)
		{
			UE_LOG(LogVendingTower, Warning, TEXT("[Match] AI 를 만들지 못했습니다"));
			if (Bot) Bot->Destroy();
			return;
		}
		if (GameSession)
		{
			PS->SetPlayerId(GameSession->GetNextPlayerID());   // 팀 색과 순서가 이 번호로 정해진다
		}
		PS->SetPlayerName(BotCount > 1 ? FString::Printf(TEXT("AI %d"), Index + 1) : FString(TEXT("AI")));
		PS->SetIsABot(true);
		PS->SetHost(false);
		PS->SetReady(true);
		Bot->SetLevel(BotLevel);
		Bot->HandlePhaseChanged(GetCurrentPhase());
		UE_LOG(LogVendingTower, Log, TEXT("[Match] AI 입장: %s"), *PS->GetPlayerName());
	}
}

// ---------------------------------------------------------------- 입장·퇴장

void AVTGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// 기본 동작(바로 폰 스폰)을 막는다. 대기실(방)에 있는 동안은 관전 카메라로 둔다.
	if (NewPlayer)
	{
		NewPlayer->ChangeState(NAME_Spectating);
		NewPlayer->ClientGotoState(NAME_Spectating);
	}
}

void AVTGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (NewPlayer)
	{
		if (AVTPlayerState* PS = NewPlayer->GetPlayerState<AVTPlayerState>())
		{
			PS->SetHost(NewPlayer->IsLocalController());
			PS->SetReady(false);
		}
	}

	SpawnBots();   // 사람이 먼저 번호를 받은 뒤에

	const int32 Count = GetMatchPlayers().Num();
	UE_LOG(LogVendingTower, Log, TEXT("[Match] 입장: %s (%d/%d)"),
		NewPlayer && NewPlayer->PlayerState ? *NewPlayer->PlayerState->GetPlayerName() : TEXT("?"), Count, PlayersToStart);

	if (bAutoStartWhenFull && !bMatchStarted && Count >= PlayersToStart)
	{
		bMatchStarted = true;
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &AVTGameMode::StartMatchInternal, bTutorial ? 0.1f : 1.0f, false);
	}
}

void AVTGameMode::Logout(AController* Exiting)
{
	APlayerState* Leaving = Exiting ? Exiting->PlayerState : nullptr;
	Super::Logout(Exiting);

	const EVTMatchPhase Phase = GetCurrentPhase();
	UE_LOG(LogVendingTower, Log, TEXT("[Match] 퇴장: %s (단계 %s)"),
		Leaving ? *Leaving->GetPlayerName() : TEXT("?"), *UEnum::GetValueAsString(Phase));

	// 대기실에서는 그냥 빈 자리로 남기고 방을 유지한다
	if (!bMatchStarted || Phase == EVTMatchPhase::WaitingForPlayers || Phase == EVTMatchPhase::Result)
	{
		if (bMatchStarted && Phase == EVTMatchPhase::Result)
		{
			UpdateSeries(Exiting);   // 둘이 하다 한 명이 나갔으면 다음 판은 없다
		}
		return;
	}

	// 판 도중 이탈: 탈락하지 않은 사람이 2명 이상 남아 있으면 계속 진행하고, 1명 이하가 되면 즉시 결과를 낸다
	TArray<AController*> RemainingPlayers;
	for (AController* PC : GetMatchPlayers())
	{
		if (PC != Exiting && PC->PlayerState != Leaving && !IsEliminated(PC->PlayerState))
		{
			RemainingPlayers.Add(PC);
		}
	}
	if (RemainingPlayers.Num() >= 2)
	{
		UE_LOG(LogVendingTower, Log, TEXT("[Match] %d명이 남아 경기를 계속 진행합니다"), RemainingPlayers.Num());
		return;
	}
	APlayerState* Remaining = RemainingPlayers.Num() == 1 ? RemainingPlayers[0]->PlayerState : nullptr;
	EnterResult(Remaining);
	UpdateSeries(Exiting);
}

// ---------------------------------------------------------------- 대기실(방) 요청

bool AVTGameMode::CanStartMatch() const
{
	if (bMatchStarted || GetCurrentPhase() != EVTMatchPhase::WaitingForPlayers)
	{
		return false;
	}

	const TArray<AController*> Players = GetMatchPlayers();
	if (Players.Num() < PlayersToStart)
	{
		return false;
	}

	for (AController* PC : Players)
	{
		if (IsHostController(PC))
		{
			continue;
		}
		const AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>();
		if (!PS || !PS->bIsReady)
		{
			return false;
		}
	}
	return true;
}

void AVTGameMode::SetPlayerReady(AVTPlayerController* PC, bool bReady)
{
	if (!PC || GetCurrentPhase() != EVTMatchPhase::WaitingForPlayers || bMatchStarted)
	{
		return;
	}
	if (AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>())
	{
		PS->SetReady(bReady);
	}
}

void AVTGameMode::RequestStartMatch(AVTPlayerController* Requester)
{
	if (!IsHostController(Requester) || !CanStartMatch())
	{
		return;
	}

	bMatchStarted = true;
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	StartMatchInternal();
}

void AVTGameMode::RequestStepRoomTime(AVTPlayerController* Requester, int32 Which, int32 Direction)
{
	AVTGameState* GS = GetVTGameState();
	if (!GS || bMatchStarted || GetCurrentPhase() != EVTMatchPhase::WaitingForPlayers || !IsHostController(Requester)
		|| Which < 0 || Which > AVTGameState::RoomRoundsOption || Direction == 0)
	{
		return;
	}
	if (Which == AVTGameState::RoomRoundsOption)
	{
		RoundsToWin = Direction > 0 && PlayersToStart > 1 ? 2 : 1;
		GS->RoundsToWin = RoundsToWin;
		GS->ForceNetUpdate();
		GS->OnRoomInfoChanged.Broadcast();
		return;
	}

	float& Duration = Which == 0 ? ExploreDuration : Which == 1 ? StackDuration : FightDuration;
	Duration = AVTGameState::StepRoomTime(Which, Duration, Direction);
	GS->SetRoomInfo(RoomName, bQuickMatch, PlayersToStart, ExploreDuration, StackDuration, FightDuration, ResultDuration);
}

void AVTGameMode::RequestReturnToRoom(AVTPlayerController* Requester)
{
	if (!IsHostController(Requester) || GetCurrentPhase() != EVTMatchPhase::Result)
	{
		return;
	}

	FinishMatch();
}

void AVTGameMode::StartMatchInternal()
{
	NotifySessionInProgress(true);
	ResetSeries();
	StartExplore();
	if (bTutorial && !AVTTutorial::Get(GetWorld()))
	{
		GetWorld()->SpawnActor<AVTTutorial>();
	}
}

// ---------------------------------------------------------------- 단계

void AVTGameMode::SetPhase(EVTMatchPhase Phase, float Duration, void (AVTGameMode::*Next)())
{
	if (Phase != EVTMatchPhase::Fight && PracticeStack.IsValid())
	{
		PracticeStack->Destroy();
		PracticeStack.Reset();
	}
	if (Phase != EVTMatchPhase::Fight && PracticeDummy.IsValid())
	{
		PracticeDummy->Destroy();
		PracticeDummy.Reset();
	}
	if (AVTGameState* GS = GetVTGameState())
	{
		GS->SetPhase(Phase, Duration);
	}
	if (bWatchBot)
	{
		FTimerHandle Unused;
		GetWorldTimerManager().SetTimer(Unused, this, &AVTGameMode::WatchBot, 0.2f, false);
	}

	PendingNext = Next;
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	if (Next)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, FTimerDelegate::CreateUObject(this, Next), FMath::Max(Duration, 0.01f), false);
	}
}

void AVTGameMode::WatchBot()
{
	const TActorIterator<AVTBotController> Bot(GetWorld());
	APlayerController* Human = GetWorld()->GetFirstPlayerController();
	if (Bot && Human && Bot->GetPawn())
	{
		Human->SetViewTarget(Bot->GetPawn());
	}
}

void AVTGameMode::SkipPhase()
{
	if (PendingNext)
	{
		GetWorldTimerManager().ClearTimer(PhaseTimer);
		(this->*PendingNext)();
	}
	else if (GetCurrentPhase() == EVTMatchPhase::WaitingForPlayers)
	{
		bMatchStarted = true;
		StartMatchInternal();
	}
}

void AVTGameMode::StartExplore()
{
	TArray<AController*> Players = GetMatchPlayers();

	// PlayerStart 를 이름순으로 한 명에 하나씩. 엔진 기본(FindPlayerStart)은 빈 자리 중 무작위라 둘이 겹칠 수 있다
	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		Starts.Add(*It);
	}
	Starts.Sort([](const APlayerStart& A, const APlayerStart& B) { return A.GetName() < B.GetName(); });

	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		AController* PC = Players[Index];
		if (AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>())
		{
			PS->ResetTower();
		}

		FVector Location(0.0, 0.0, 200.0);
		FRotator Rotation = FRotator::ZeroRotator;
		if (Starts.IsValidIndex(Index))
		{
			Location = Starts[Index]->GetActorLocation();
			Rotation = Starts[Index]->GetActorRotation();
		}
		else
		{
			// 맵에 PlayerStart 가 부족할 때(예: 1:1:1 3인) 아레나 중앙 기준 빈 바닥에 삼각/원형으로 배치
			const int32 ExtraIndex = Index - Starts.Num();
			const double AngleRad = FMath::DegreesToRadians(ExtraIndex * 180.0);
			const FVector Probe(2400.0 * FMath::Cos(AngleRad), 2400.0 * FMath::Sin(AngleRad), 500.0);
			Location = ProjectToGround(Probe, nullptr) + FVector(0.0, 0.0, 100.0);
			Rotation = (-FVector(Location.X, Location.Y, 0.0)).Rotation();
		}

		const TSubclassOf<APawn> Class = GhostPawnClass ? GhostPawnClass : TSubclassOf<APawn>(ASpectatorPawn::StaticClass());
		if (APawn* Ghost = SwapPawn(PC, Class, Location + FVector(0, 0, 200), Rotation))
		{
			// 탐색 단계에서는 상대 고스트가 보이지 않는다 (탑 위치가 숨겨진 정보)
			Ghost->bOnlyRelevantToOwner = true;
		}
	}

	if (AVTGameState* GS = GetVTGameState())
	{
		GS->WinnerPlayerState = nullptr;
		GS->bWonByCollapse = false;
		GS->FinalTowers.Reset();
	}
	EliminatedPlayers.Reset();
	EliminationStep = 0;
	MatchTowers.Reset();
	SetPhase(EVTMatchPhase::Explore, ExploreDuration, &AVTGameMode::StartStack);
}

void AVTGameMode::StartStack()
{
	for (AController* PC : GetMatchPlayers())
	{
		AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>();
		APawn* Ghost = PC->GetPawn();

		// ① 고스트가 고른 탑 위치
		const FVector Anchor = QueryTowerAnchor(Ghost);
		// 탑, 크레인, 카메라가 모두 이 방향을 쓴다: 판이 가장 길게 드러난 면을 정면으로
		const AVTGhostPawn* Explorer = Cast<AVTGhostPawn>(Ghost);
		const FRotator Facing(0.f, Explorer ? Explorer->FindStackYaw(Anchor) : 0.f, 0.f);

		// ② 그 위치에 탑을 만든다 (Owner = 그 플레이어)
		AActor* Tower = nullptr;
		if (TowerClass)
		{
			FActorSpawnParameters Params;
			Params.Owner = PC;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Tower = GetWorld()->SpawnActor<AActor>(TowerClass, Anchor, Facing, Params);
		}

		// ③ PlayerState 에 기록
		if (PS)
		{
			PS->Tower = Tower;
			if (AVTTower* Stack = Cast<AVTTower>(Tower))
			{
				Stack->OnHeightChanged.AddUniqueDynamic(PS, &AVTPlayerState::SetTowerHeight);
				Stack->OnTowerCollapsed.AddUniqueDynamic(this, &AVTGameMode::HandleTowerCollapsed);
			}
			PS->TowerAnchor = Anchor;
			PS->ForceNetUpdate();

			FMatchTower& Entry = MatchTowers.AddDefaulted_GetRef();
			Entry.Tower = Tower;
			Entry.Player = PS;
			Entry.Record.PlayerId = PS->GetPlayerId();
			Entry.Record.PlayerName = PS->GetPlayerName();
			Entry.Record.Location = Anchor;
			// 캐릭터 색과 같은 규칙: PlayerId 가 작은 순서대로 빨강, 파랑, 초록
			for (const APlayerState* Other : GetVTGameState()->PlayerArray)
			{
				Entry.Record.Team += Other && Other->GetPlayerId() < PS->GetPlayerId();
			}
		}

		// ④⑤ 고스트를 지우고 탑 위에 크레인
		const TSubclassOf<APawn> Class = CranePawnClass ? CranePawnClass : TSubclassOf<APawn>(ASpectatorPawn::StaticClass());
		const FRotator LookDown(-60.f, Ghost ? Ghost->GetActorRotation().Yaw : 0.f, 0.f);
		APawn* NewCrane = SwapPawn(PC, Class, Anchor + FVector(0, 0, CraneHeightAboveTower), CranePawnClass ? Facing : LookDown);
		if (AVTCranePawn* Crane = Cast<AVTCranePawn>(NewCrane))
		{
			Crane->SetTower(Cast<AVTTower>(Tower));
		}

		UE_LOG(LogVendingTower, Log, TEXT("[Match] %s 탑 위치 %s"), PS ? *PS->GetPlayerName() : TEXT("?"), *Anchor.ToCompactString());
	}

	SetPhase(EVTMatchPhase::Stack, StackDuration, &AVTGameMode::StartFight);
}

void AVTGameMode::StartFight()
{
	// 모두 맵 가운데에서 함께 시작: 탑 옆에서 태어나면 탑 위치가 드러난다
	const TArray<AController*> Players = GetMatchPlayers();
	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		AController* PC = Players[Index];
		const AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>();
		if (const AVTTower* Stack = PS ? Cast<AVTTower>(PS->Tower) : nullptr)
		{
			UE_LOG(LogVendingTower, Log, TEXT("[Match] %s 탑: %d개, %.0fcm"), *PS->GetPlayerName(), Stack->GetItemCount(), PS->TowerHeight);
		}
		FRotator Rotation;
		const FVector Location = FindArenaSpawn(90.f + 360.f * Index / FMath::Max(1, Players.Num()), Rotation);

		if (CharacterClass)
		{
			SwapPawn(PC, CharacterClass, Location, Rotation);
		}
		else
		{
			UE_LOG(LogVendingTower, Warning, TEXT("[Match] CharacterClass 가 비어 있습니다. BP_VT_GameMode 에서 지정하세요"));
		}
	}

	SetPhase(EVTMatchPhase::Fight, FightDuration, &AVTGameMode::StartResult);
	// 연습 대상(캐릭터·물건 더미)은 혼자 하는 방에서만: 1대1, 1대1대1 같은 멀티 방에는 없다
	if (Players.Num() == 1 && PlayersToStart == 1)
	{
		SpawnPracticeTargets();
		if (bTutorial && PracticeStack.IsValid())
		{
			PracticeStack->Destroy();   // 부술 탑은 마지막에 따로 나온다
			PracticeStack.Reset();
		}
	}
	if (Players.Num() > 1)
	{
		EliminateEmptyTowers();
	}
}

void AVTGameMode::SpawnPracticeTargets()
{
	if (PracticeDummy.IsValid() || PracticeStack.IsValid()
		|| !CharacterClass || !CharacterClass->IsChildOf(AVTVendingCharacter::StaticClass())
		|| !TowerClass || !TowerClass->IsChildOf(AVTTower::StaticClass())) return;

	constexpr int32 CanCount = 5;
	const auto* Defaults = TowerClass->GetDefaultObject<AVTTower>();
	FVTItemType Can;
	if (!Defaults->GetItemType(EVTItemKind::Can, Can)) return;
	const FVector Extent = Defaults->GetPracticeStackExtent(Can, CanCount);
	const FCollisionShape Bounds = FCollisionShape::MakeBox(Extent);
	const auto* Character = CharacterClass->GetDefaultObject<AVTVendingCharacter>();
	const float Height = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;

	// Keep the pair symmetric about the fountain even if a player or tower blocks one side.
	const FVector Above = FVector::UpVector * 250.f;
	for (const FVector& Spot : {PracticeDummySpot, FVector(-420, 0, 0), FVector(0, -560, 0), FVector(-560, 0, 0)})
	{
		const FVector DummyGround = ProjectToGround(Above + Spot, nullptr);
		const FVector StackGround = ProjectToGround(Above - Spot, nullptr);
		if (DummyGround.Z > 10.f || StackGround.Z > 10.f || GetWorld()->OverlapBlockingTestByChannel(
			StackGround + FVector::UpVector * (Extent.Z + 1.f), FQuat::Identity, ECC_Pawn, Bounds)) continue;

		const FVector Location = DummyGround + FVector::UpVector * (Height + 1.f);
		AVTVendingCharacter* Dummy = GetWorld()->SpawnActor<AVTVendingCharacter>(CharacterClass, Location, Spot.Rotation(), Params);
		if (!Dummy) continue;
		AVTTower* Stack = GetWorld()->SpawnActor<AVTTower>(TowerClass, StackGround, FRotator::ZeroRotator);
		if (!Stack || !Stack->BuildPracticeStack(CanCount))
		{
			if (Stack) Stack->Destroy();
			Dummy->Destroy();
			continue;
		}
		Dummy->MakePracticeDummy();
		PracticeDummy = Dummy;
		PracticeStack = Stack;
		UE_LOG(LogVendingTower, Log, TEXT("[Match] Practice dummy spawned at %s"), *Location.ToCompactString());
		UE_LOG(LogVendingTower, Log, TEXT("[Match] Practice stack: %d cans at %s"), Stack->GetItemCount(), *StackGround.ToCompactString());
		return;
	}
	UE_LOG(LogVendingTower, Warning, TEXT("[Match] Could not place practice targets around the fountain"));
}

AVTTower* AVTGameMode::SpawnTutorialTower()
{
	const AVTPlayerState* PS = GetMatchPlayers().IsEmpty() ? nullptr : GetMatchPlayers()[0]->GetPlayerState<AVTPlayerState>();
	const FVector Mine = PS ? PS->TowerAnchor : FVector::ZeroVector;
	FVector Best(560.0, 0.0, 0.0);
	double BestDistance = -1.0;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		// 시작 자리는 늘 비어 있고 걸어갈 수 있다
		const double Distance = FVector::Dist2D(It->GetActorLocation(), Mine);
		if (Distance > BestDistance)
		{
			BestDistance = Distance;
			Best = ProjectToGround(It->GetActorLocation(), nullptr);
		}
	}
	AVTTower* Stack = TowerClass && TowerClass->IsChildOf(AVTTower::StaticClass())
		? GetWorld()->SpawnActor<AVTTower>(TowerClass, Best, FRotator::ZeroRotator) : nullptr;
	if (Stack && !Stack->BuildPracticeStack(3))
	{
		Stack->Destroy();
		return nullptr;
	}
	PracticeStack = Stack;
	return Stack;
}

void AVTGameMode::StartResult()
{
	EnterResult(nullptr);
}

void AVTGameMode::HandleTowerCollapsed(AVTTower* CollapsedTower)
{
	AVTGameState* GS = GetVTGameState();
	if (!CollapsedTower || !GS || GS->CurrentPhase != EVTMatchPhase::Fight)
	{
		return;
	}

	const APlayerState* CollapsedPS = nullptr;
	for (APlayerState* PSBase : GS->PlayerArray)
	{
		const AVTPlayerState* PS = Cast<AVTPlayerState>(PSBase);
		if (PS && !PS->IsOnlyASpectator() && PS->Tower == CollapsedTower)
		{
			CollapsedPS = PS;
			break;
		}
	}
	if (!CollapsedPS)
	{
		if (const AController* OwnerController = Cast<AController>(CollapsedTower->GetOwner()))
		{
			CollapsedPS = OwnerController->GetPlayerState<APlayerState>();
		}
	}
	if (!CollapsedPS || IsEliminated(CollapsedPS))
	{
		return;
	}
	APlayerState* Fallen = const_cast<APlayerState*>(CollapsedPS);
	EliminatedPlayers.Add({ Fallen, ++EliminationStep });
	UE_LOG(LogVendingTower, Log, TEXT("[Match] 탑 붕괴: %s 탈락 (%d번째)"), *CollapsedPS->GetPlayerName(), EliminationStep);

	CheckLastStanding();
	MakeSpectator(Fallen);   // 싸움이 아직 계속되면 관전으로
}

void AVTGameMode::EliminateEmptyTowers()
{
	// 싸움 시작과 함께 동시에 탈락하므로 모두 같은 순번
	TArray<AVTPlayerState*> Empty;
	for (const AController* PC : GetMatchPlayers())
	{
		AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>();
		const AVTTower* Stack = PS ? Cast<AVTTower>(PS->Tower) : nullptr;
		if (!Stack || Stack->GetItemCount() > 0 || IsEliminated(PS))
		{
			continue;
		}
		Empty.Add(PS);
	}
	if (Empty.IsEmpty())
	{
		return;
	}
	++EliminationStep;
	for (AVTPlayerState* PS : Empty)
	{
		PS->bStackedNothing = true;
		PS->ForceNetUpdate();
		EliminatedPlayers.Add({ PS, EliminationStep });
		UE_LOG(LogVendingTower, Log, TEXT("[Match] 쌓은 물건 없음: %s 탈락"), *PS->GetPlayerName());
	}
	CheckLastStanding();
	for (AVTPlayerState* PS : Empty)
	{
		MakeSpectator(PS);
	}
}

void AVTGameMode::CheckLastStanding()
{
	// 탈락하지 않은 사람이 한 명만 남을 때까지 싸움은 계속된다 (1대1이면 바로, 1대1대1이면 두 번째 붕괴에서 끝)
	APlayerState* LastStanding = nullptr;
	int32 Survivors = 0;
	for (APlayerState* PSBase : GetVTGameState()->PlayerArray)
	{
		const AVTPlayerState* PS = Cast<AVTPlayerState>(PSBase);
		if (!PS || PS->IsOnlyASpectator() || IsEliminated(PS))
		{
			continue;
		}
		++Survivors;
		LastStanding = PSBase;
	}

	if (Survivors <= 1)
	{
		EnterResult(LastStanding, true);   // 아무도 못 쌓았으면 0명: 무승부
	}
	else
	{
		UE_LOG(LogVendingTower, Log, TEXT("[Match] 남은 플레이어 %d명, 싸움 계속"), Survivors);
	}
}

bool AVTGameMode::IsEliminated(const APlayerState* PS) const
{
	return GetEliminationStep(PS) > 0;
}

int32 AVTGameMode::GetEliminationStep(const APlayerState* PS) const
{
	const FEliminated* Found = PS ? EliminatedPlayers.FindByPredicate([PS](const FEliminated& Out) { return Out.Player.Get() == PS; }) : nullptr;
	return Found ? Found->Step : 0;
}

int32 AVTGameMode::ComputeRank(const APlayerState* PS) const
{
	const AVTPlayerState* Mine = Cast<AVTPlayerState>(PS);
	const AVTGameState* GS = GetVTGameState();
	if (!Mine || !GS)
	{
		return 0;
	}
	const int32 MyStep = GetEliminationStep(Mine);
	int32 Rank = 1;
	for (const APlayerState* Other : GS->PlayerArray)
	{
		const AVTPlayerState* Rival = Cast<AVTPlayerState>(Other);
		if (!Rival || Rival == Mine || Rival->IsOnlyASpectator())
		{
			continue;
		}
		const int32 RivalStep = GetEliminationStep(Rival);
		const bool bAhead = MyStep == 0
			? RivalStep == 0 && Rival->TowerHeight > Mine->TowerHeight + UE_KINDA_SMALL_NUMBER   // 살아남은 사람끼리는 높이순
			: RivalStep == 0 || RivalStep > MyStep;                                                // 탈락했으면 늦게 탈락한 사람이 위
		Rank += bAhead;
	}
	return Rank;
}

void AVTGameMode::MakeSpectator(APlayerState* PS)
{
	const AVTGameState* GS = GetVTGameState();
	AController* PC = PS ? PS->GetOwningController() : nullptr;
	if (!GS || GS->CurrentPhase != EVTMatchPhase::Fight || !PC)
	{
		return;
	}
	const APawn* Old = PC->GetPawn();
	const FVector Location = (Old ? Old->GetActorLocation() : ProjectToGround(FVector(0.0, 0.0, 500.0), nullptr)) + FVector(0.0, 0.0, 60.0);
	const FRotator Rotation(0.f, PC->GetControlRotation().Yaw, 0.f);
	const TSubclassOf<APawn> Class = GhostPawnClass && GhostPawnClass->IsChildOf(AVTGhostPawn::StaticClass())
		? GhostPawnClass : TSubclassOf<APawn>(AVTGhostPawn::StaticClass());
	if (AVTGhostPawn* Ghost = Cast<AVTGhostPawn>(SwapPawn(PC, Class, Location, Rotation)))
	{
		Ghost->bOnlyRelevantToOwner = true;   // 탐색 때처럼 다른 사람에게는 보이지 않는다
		Ghost->BecomeSpectator();
		UE_LOG(LogVendingTower, Log, TEXT("[Match] %s 관전 시작"), *PS->GetPlayerName());
	}
}

void AVTGameMode::PublishFinalTowers()
{
	AVTGameState* GS = GetVTGameState();
	GS->FinalTowers.Reset();
	for (FMatchTower& Entry : MatchTowers)
	{
		FVTTowerRecord& Record = Entry.Record;
		const AVTTower* Stack = Cast<AVTTower>(Entry.Tower.Get());
		Record.Height = Stack ? Stack->GetHeight() : 0.f;
		const AVTPlayerState* PS = Entry.Player.Get();
		if (PS && GS->PlayerArray.Contains(PS))
		{
			Record.bStackedNothing = PS->bStackedNothing;
			Record.bEliminated = IsEliminated(PS);
			Record.Rank = ComputeRank(PS);
		}
		GS->FinalTowers.Add(Record);
	}
}

void AVTGameMode::EnterResult(APlayerState* ForcedWinner, bool bByCollapse)
{
	AVTGameState* GS = GetVTGameState();
	if (!GS || GS->CurrentPhase == EVTMatchPhase::Result)
	{
		return;
	}

	APlayerState* Winner = ForcedWinner;
	if (!Winner && !bByCollapse)
	{
		// 탑 높이 비교. 같으면 무승부(None) — 동점 규칙은 기획 미정
		const AVTPlayerState* Best = nullptr;
		bool bTie = false;
		for (APlayerState* PSBase : GS->PlayerArray)
		{
			const AVTPlayerState* PS = Cast<AVTPlayerState>(PSBase);
			if (!PS || PS->IsOnlyASpectator() || IsEliminated(PS))   // 시간이 끝나면 탈락하지 않은 사람끼리 높이 비교
			{
				continue;
			}
			if (!Best || PS->TowerHeight > Best->TowerHeight)
			{
				Best = PS;
				bTie = false;
			}
			else if (FMath::IsNearlyEqual(PS->TowerHeight, Best->TowerHeight))
			{
				bTie = true;
			}
		}
		Winner = bTie ? nullptr : const_cast<AVTPlayerState*>(Best);
	}

	GS->WinnerPlayerState = Winner;
	GS->bWonByCollapse = bByCollapse;
	PublishFinalTowers();
	if (AVTPlayerState* WinnerPS = Cast<AVTPlayerState>(Winner))
	{
		++WinnerPS->RoundWins;
		WinnerPS->ForceNetUpdate();
	}
	UpdateSeries();
	GS->ForceNetUpdate();
	UE_LOG(LogVendingTower, Log, TEXT("[Match] 결과: %s"), Winner ? *FString::Printf(TEXT("%s 승리"), *Winner->GetPlayerName()) : TEXT("무승부"));

	if (const UVTBotNav* Nav = GetWorld()->GetSubsystem<UVTBotNav>(); Nav && Nav->IsReady())
	{
		Nav->LogStats();
	}
	SetPhase(EVTMatchPhase::Result, ResultDuration, &AVTGameMode::FinishMatch);
}

void AVTGameMode::FinishMatch()
{
	const AVTGameState* GS = GetVTGameState();
	if (GS && !GS->bSeriesOver)
	{
		StartNextRound();
		return;
	}
	// 게임이 끝나면 세션을 깨지 않고 같은 방(대기실)으로 돌아간다
	ReturnToRoom();
}

void AVTGameMode::ResetSeries()
{
	AVTGameState* GS = GetVTGameState();
	if (!GS)
	{
		return;
	}
	GS->RoundsToWin = RoundsToWin;
	GS->RoundNumber = 1;
	GS->bSeriesOver = true;
	GS->SeriesWinner = nullptr;
	for (APlayerState* Player : GS->PlayerArray)
	{
		if (AVTPlayerState* PS = Cast<AVTPlayerState>(Player))
		{
			PS->RoundWins = 0;
			PS->ForceNetUpdate();
		}
	}
}

void AVTGameMode::UpdateSeries(const AController* Leaving)
{
	AVTGameState* GS = GetVTGameState();
	if (!GS || GS->CurrentPhase == EVTMatchPhase::WaitingForPlayers)
	{
		return;
	}
	AVTPlayerState* Best = nullptr;
	bool bTie = false;
	int32 Present = 0;
	for (const AController* PC : GetMatchPlayers())
	{
		AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>();
		if (PC == Leaving || !PS)
		{
			continue;
		}
		++Present;
		bTie = Best ? (PS->RoundWins == Best->RoundWins || (bTie && PS->RoundWins < Best->RoundWins)) : false;
		if (!Best || PS->RoundWins > Best->RoundWins)
		{
			Best = PS;
		}
	}
	const bool bEnough = Best && Best->RoundWins >= RoundsToWin;
	GS->bSeriesOver = RoundsToWin <= 1 || Present < 2 || bEnough || GS->RoundNumber >= MaxRounds;
	GS->SeriesWinner = GS->bSeriesOver && !bTie ? Best : nullptr;
	GS->ForceNetUpdate();
}

void AVTGameMode::StartNextRound()
{
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	ClearMatchActors();
	if (AVTGameState* GS = GetVTGameState())
	{
		++GS->RoundNumber;
		UE_LOG(LogVendingTower, Log, TEXT("[Match] %d번째 판 시작"), GS->RoundNumber);
	}
	StartExplore();
}

void AVTGameMode::ReturnToRoom()
{
	GetWorldTimerManager().ClearTimer(PhaseTimer);
	PendingNext = nullptr;
	bMatchStarted = false;
	ResetSeries();

	ClearMatchActors();

	for (AController* PC : GetMatchPlayers())
	{
		if (APawn* OldPawn = PC->GetPawn())
		{
			PC->UnPossess();
			OldPawn->Destroy();
		}
		APlayerController* Human = Cast<APlayerController>(PC);
		if (Human)
		{
			Human->ChangeState(NAME_Spectating);
			Human->ClientGotoState(NAME_Spectating);
		}

		if (AVTPlayerState* PS = PC->GetPlayerState<AVTPlayerState>())
		{
			PS->ResetTower();
			PS->SetReady(!Human);   // AI 는 늘 준비 완료
		}
	}

	if (AVTGameState* GS = GetVTGameState())
	{
		GS->WinnerPlayerState = nullptr;
		GS->bWonByCollapse = false;
		GS->FinalTowers.Reset();
		GS->ForceNetUpdate();
	}

	NotifySessionInProgress(false);
	SetPhase(EVTMatchPhase::WaitingForPlayers, 0.f, nullptr);
	UE_LOG(LogVendingTower, Log, TEXT("[Match] 방(대기실)으로 복귀"));
}

void AVTGameMode::ClearMatchActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<AActor*> ToDestroy;
	for (TActorIterator<AVTTower> It(World); It; ++It)
	{
		ToDestroy.Add(*It);
	}
	for (TActorIterator<AVTStackItem> It(World); It; ++It)
	{
		ToDestroy.Add(*It);
	}
	for (AActor* Actor : ToDestroy)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
}

void AVTGameMode::NotifySessionInProgress(bool bInProgress)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVTSessionSubsystem* Sessions = GI->GetSubsystem<UVTSessionSubsystem>())
		{
			Sessions->SetMatchInProgress(bInProgress);
		}
	}
}

// ---------------------------------------------------------------- 도우미

APawn* AVTGameMode::SwapPawn(AController* PC, TSubclassOf<APawn> Class, const FVector& Location, const FRotator& Rotation)
{
	if (!PC || !Class)
	{
		return nullptr;
	}

	if (APawn* Old = PC->GetPawn())
	{
		PC->UnPossess();
		Old->Destroy();
	}

	FActorSpawnParameters Params;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	APawn* NewPawn = GetWorld()->SpawnActor<APawn>(Class, Location, Rotation, Params);
	if (!NewPawn)
	{
		UE_LOG(LogVendingTower, Warning, TEXT("[Match] %s 폰을 만들지 못했습니다"), *GetNameSafe(Class));
		return nullptr;
	}

	APlayerController* Human = Cast<APlayerController>(PC);
	if (Human && Human->IsInState(NAME_Spectating))
	{
		Human->ChangeState(NAME_Playing);
		Human->ClientGotoState(NAME_Playing);
	}
	PC->Possess(NewPawn);
	if (Human)
	{
		Human->ClientSetRotation(Rotation, true);
	}
	else
	{
		PC->SetControlRotation(Rotation);
	}
	return NewPawn;
}

FVector AVTGameMode::FindArenaSpawn(float AngleDeg, FRotator& OutRotation) const
{
	// a map with a ceiling (subway station) marks its bounds, so the search starts below the ceiling
	double Top = 3000.0;
	for (TActorIterator<ATriggerBox> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("VTIndoorArena"))) Top = 400.0;
	}
	// rings around the centre; skip spots on top of props or other fighters
	for (const float Radius : { 350.f, 550.f, 250.f, 750.f })
	{
		for (int32 Step = 0; Step < 6; ++Step)
		{
			const float Angle = FMath::DegreesToRadians(AngleDeg + Step * 60.f);
			const FVector Spot(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0);
			FHitResult Hit;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(VTArenaSpawn), false);
			if (GetWorld()->LineTraceSingleByChannel(Hit, Spot + FVector(0, 0, Top), Spot - FVector(0, 0, 1000), ECC_WorldStatic, Params)
				&& Hit.ImpactPoint.Z < 60.0)
			{
				OutRotation = FRotator(0.f, (-Spot).Rotation().Yaw, 0.f);
				return Hit.ImpactPoint + FVector(0, 0, 100);
			}
		}
	}
	OutRotation = FRotator::ZeroRotator;
	return FVector(0, 0, 150);
}

FVector AVTGameMode::QueryTowerAnchor(APawn* Ghost) const
{
	if (!Ghost)
	{
		return FVector::ZeroVector;
	}
	if (Ghost->GetClass()->ImplementsInterface(UVTTowerAnchorProvider::StaticClass()))
	{
		return IVTTowerAnchorProvider::Execute_GetTowerAnchor(Ghost);
	}
	return ProjectToGround(Ghost->GetActorLocation(), Ghost);
}

FVector AVTGameMode::ProjectToGround(const FVector& Location, const AActor* Ignore) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(VTTowerAnchor), false, Ignore);
	const FVector End = Location - FVector(0, 0, 100000.f);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Location, End, ECC_WorldStatic, Params))
	{
		return Hit.ImpactPoint;
	}
	return FVector(Location.X, Location.Y, 0.f);
}
