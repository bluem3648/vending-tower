#include "VTSessionSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Interfaces/OnlineFriendsInterface.h"
#include "Interfaces/OnlinePresenceInterface.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "VTLoadingSubsystem.h"
#include "VendingTower.h"

#define LOCTEXT_NAMESPACE "VTSession"

namespace
{
	/**
	 * 다른 방에 접속하다 만 연결(PendingNetGame)이 남아 있으면 맵을 열기 전에 끊는다.
	 * 남아 있으면 엔진이 새 월드를 클라이언트로 보고 게임모드를 만들지 않아 "Couldn't spawn player" 로 강제 종료된다.
	 */
	void CancelStalePendingConnection(UWorld* World)
	{
		if (GEngine && World && GEngine->PendingNetGameFromWorld(World))
		{
			UE_LOG(LogVendingTower, Warning, TEXT("[Session] 끝나지 않은 접속 시도를 취소하고 맵을 연다"));
			GEngine->CancelPending(World);
		}
	}
}

const FName UVTSessionSubsystem::GameKey(TEXT("GAME"));
const FString UVTSessionSubsystem::GameValue(TEXT("VendingTower"));
const FName UVTSessionSubsystem::RoomNameKey(TEXT("ROOM_NAME"));
const FName UVTSessionSubsystem::QuickMatchKey(TEXT("QUICK_MATCH"));
const FName UVTSessionSubsystem::InProgressKey(TEXT("IN_PROGRESS"));
const FName UVTSessionSubsystem::ArenaKey(TEXT("ARENA"));

const TArray<FVTArenaInfo>& UVTSessionSubsystem::GetArenas()
{
	static const TArray<FVTArenaInfo> Arenas = {
		{ NSLOCTEXT("VTSession", "ArenaBasic", "컨테이너 골목"), TEXT("/Game/VendingTower/Maps/L_Arena"), TEXT("T_VT_Map_Arena") },
		{ NSLOCTEXT("VTSession", "ArenaWide", "창고 단지"), TEXT("/Game/VendingTower/Maps/L_Arena_Wide"), TEXT("T_VT_Map_Wide") },
		{ NSLOCTEXT("VTSession", "ArenaSubway", "지하철역"), TEXT("/Game/VendingTower/Maps/L_Arena_Subway"), TEXT("T_VT_Map_Subway") },
	};
	return Arenas;
}

FText UVTSessionSubsystem::GetArenaName(int32 ArenaIndex)
{
	return GetArenas().IsValidIndex(ArenaIndex) ? GetArenas()[ArenaIndex].Name
		: NSLOCTEXT("VTSession", "ArenaUnknown", "알 수 없는 맵");
}

int32 UVTSessionSubsystem::FindArenaIndex(const UWorld* World)
{
	if (!World)
	{
		return INDEX_NONE;
	}
	const FString Current = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	return GetArenas().IndexOfByPredicate([&Current](const FVTArenaInfo& Arena) { return Arena.Map == Current; });
}

FString UVTSessionSubsystem::GetArenaPath(int32 ArenaIndex) const
{
	return ArenaIndex > 0 && GetArenas().IsValidIndex(ArenaIndex) ? GetArenas()[ArenaIndex].Map : ArenaMap;
}

IOnlineSessionPtr UVTSessionSubsystem::GetSessionInterface() const
{
	if (IOnlineSubsystem* Online = Online::GetSubsystem(GetWorld()))
	{
		return Online->GetSessionInterface();
	}
	return nullptr;
}

bool UVTSessionSubsystem::IsUsingSteam() const
{
	const IOnlineSubsystem* Online = Online::GetSubsystem(GetWorld());
	return Online && Online->GetSubsystemName() != NULL_SUBSYSTEM;
}

FString UVTSessionSubsystem::GetLocalPlayerDisplayName() const
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const ULocalPlayer* LocalPlayer = GI->GetFirstGamePlayer())
		{
			const FString Nick = LocalPlayer->GetNickname();
			if (!Nick.IsEmpty())
			{
				return Nick;
			}
		}
	}
	return LOCTEXT("Player", "플레이어").ToString();
}

FString UVTSessionSubsystem::GetDefaultRoomName() const
{
	const FString Nick = GetLocalPlayerDisplayName();
	if (!Nick.IsEmpty() && Nick != LOCTEXT("Player", "플레이어").ToString())
	{
		return FText::Format(LOCTEXT("RoomOf", "{0}의 방"), FText::FromString(Nick)).ToString().Left(24);
	}
	return LOCTEXT("DefaultRoom", "자판기 타워 대결").ToString();
}

FString UVTSessionSubsystem::SanitizeRoomName(const FString& RawName, const FString& Fallback)
{
	FString Clean = RawName.TrimStartAndEnd();
	Clean.ReplaceInline(TEXT("\r"), TEXT(" "));
	Clean.ReplaceInline(TEXT("\n"), TEXT(" "));
	if (Clean.IsEmpty())
	{
		Clean = Fallback;
	}
	if (Clean.Len() > 24)
	{
		Clean = Clean.Left(24);
	}
	return Clean;
}

FString UVTSessionSubsystem::BuildListenOptions(const FVTRoomCreateOptions& Options) const
{
	const int32 Bots = Options.GetEffectiveBotCount();
	FString Params = FString::Printf(TEXT("listen?Players=%d"), Options.GetEffectiveMaxPlayers() + Bots);
	if (Bots > 0)
	{
		Params += FString::Printf(TEXT("?Bots=%d?BotLevel=%d"), Bots, static_cast<int32>(Options.BotLevel));
	}
	if (Options.bQuickMatch)
	{
		Params += TEXT("?Explore=10?Stack=8?Fight=60?Result=6");
	}
	return Params;
}

void UVTSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
	}
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		InviteHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(
			FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &ThisClass::HandleInviteAccepted));
	}
}

void UVTSessionSubsystem::Deinitialize()
{
	CancelDeferredAction();
	ClearAllSessionDelegates();
	if (IOnlineSessionPtr Sessions = GetSessionInterface(); Sessions && InviteHandle.IsValid())
	{
		Sessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
	}
	InviteHandle.Reset();
	if (GEngine)
	{
		if (TravelFailureHandle.IsValid())
		{
			GEngine->OnTravelFailure().Remove(TravelFailureHandle);
			TravelFailureHandle.Reset();
		}
		if (NetworkFailureHandle.IsValid())
		{
			GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
			NetworkFailureHandle.Reset();
		}
	}
	ActiveOp = EActiveOp::None;
	AfterDestroy = EAfterDestroy::None;
	Super::Deinitialize();
}

void UVTSessionSubsystem::ClearAllSessionDelegates()
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		if (CreateHandle.IsValid())  { Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle); }
		if (FindHandle.IsValid())    { Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle); }
		if (JoinHandle.IsValid())    { Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle); }
		if (DestroyHandle.IsValid()) { Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle); }
	}
	CreateHandle.Reset();
	FindHandle.Reset();
	JoinHandle.Reset();
	DestroyHandle.Reset();
}

void UVTSessionSubsystem::CancelDeferredAction()
{
	if (DeferredActionHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DeferredActionHandle);
		DeferredActionHandle.Reset();
	}
}

void UVTSessionSubsystem::ScheduleDeferredAction(float DelaySeconds, TFunction<void()> Action)
{
	CancelDeferredAction();
	TWeakObjectPtr<UVTSessionSubsystem> WeakThis(this);
	DeferredActionHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakThis, Action = MoveTemp(Action)](float)
		{
			if (UVTSessionSubsystem* Self = WeakThis.Get())
			{
				Self->DeferredActionHandle.Reset();
				if (Action)
				{
					Action();
				}
			}
			return false;
		}),
		FMath::Max(0.01f, DelaySeconds));
}

void UVTSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	UE_LOG(LogVendingTower, Error, TEXT("[Session] 맵 이동 실패 (%d): %s"), static_cast<int32>(FailureType), *ErrorString);

	ResetFailedConnection();
	Fail(FText::Format(LOCTEXT("TravelFailed", "방으로 이동하지 못했습니다 ({0})"), FText::FromString(ErrorString)).ToString());
}

void UVTSessionSubsystem::ResetFailedConnection()
{
	CancelDeferredAction();
	ClearAllSessionDelegates();
	ActiveOp = EActiveOp::None;
	AfterDestroy = EAfterDestroy::None;
	ActiveRoomOptions = FVTRoomCreateOptions();
	bSessionStarted = false;
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->CancelTravel();
	}

	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		const EOnlineSessionState::Type State = Sessions->GetSessionState(NAME_GameSession);
		if (State != EOnlineSessionState::NoSession && State != EOnlineSessionState::Destroying)
		{
			UE_LOG(LogVendingTower, Log, TEXT("[Session] 연결 실패 후 이전 세션 정리"));
			Sessions->DestroySession(NAME_GameSession);
		}
	}
}

void UVTSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	UGameInstance* GI = GetGameInstance();
	const FWorldContext* Context = GI ? GI->GetWorldContext() : nullptr;
	if (!Context || (World ? World->GetGameInstance() != GI
		: !Context->PendingNetGame || Context->PendingNetGame->NetDriver != NetDriver))
	{
		return;
	}
	UE_LOG(LogVendingTower, Error, TEXT("[Session] 네트워크 실패 (%d): %s"), static_cast<int32>(FailureType), *ErrorString);

	const UVTLoadingSubsystem* Loading = GI->GetSubsystem<UVTLoadingSubsystem>();
	const bool bConnecting = ActiveOp != EActiveOp::None || (Loading && Loading->IsLoadingVisible());
	const bool bClientDisconnected = NetDriver && NetDriver->GetNetMode() == NM_Client
		&& (NetDriver->NetDriverName == NAME_GameNetDriver || NetDriver->NetDriverName == NAME_PendingNetDriver);
	if (bClientDisconnected)
	{
		ResetFailedConnection();
	}
	if (bConnecting)
	{
		if (!bClientDisconnected)
		{
			CancelDeferredAction();
			AfterDestroy = EAfterDestroy::None;
			if (UVTLoadingSubsystem* ActiveLoading = GI->GetSubsystem<UVTLoadingSubsystem>())
			{
				ActiveLoading->CancelTravel();
			}
		}
		Fail(FText::Format(LOCTEXT("ConnectFailed", "연결에 실패했습니다 ({0})"), FText::FromString(ErrorString)).ToString());
	}
}

void UVTSessionSubsystem::Fail(const FString& Reason)
{
	ActiveOp = EActiveOp::None;
	UE_LOG(LogVendingTower, Warning, TEXT("[Session] 실패: %s"), *Reason);
	OnSessionFailed.Broadcast(Reason);
	if (bJoiningInvite)
	{
		bJoiningInvite = false;
		const UWorld* World = GetWorld();
		if (World && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) != MainMenuMap)
		{
			// 초대를 받고 원래 방을 이미 정리했다. 갈 곳이 없으니 메뉴로 돌아가 이유를 보여 준다
			Notice = Reason;
			LeaveMatch();
		}
	}
}

// ---------------------------------------------------------------- 만들기

void UVTSessionSubsystem::CreateMatch()
{
	CreateMatchWithOptions(FVTRoomCreateOptions());
}

void UVTSessionSubsystem::CreateMatchWithOptions(const FVTRoomCreateOptions& Options)
{
	if (ActiveOp == EActiveOp::Creating || ActiveOp == EActiveOp::Destroying)
	{
		UE_LOG(LogVendingTower, Warning, TEXT("[Session] 방 생성 요청 무시 (현재 작업 진행 중: %d)"), static_cast<int32>(ActiveOp));
		return;
	}

	ActiveRoomOptions = Options;
	ActiveRoomOptions.MaxPlayers = Options.GetEffectiveMaxPlayers();
	ActiveRoomOptions.bSoloPractice = (ActiveRoomOptions.MaxPlayers == 1);
	ActiveRoomOptions.RoomName = SanitizeRoomName(Options.RoomName, GetDefaultRoomName());
	bCreateRetryUsed = false;

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		Fail(LOCTEXT("NoService", "온라인 서비스를 찾을 수 없습니다").ToString());
		return;
	}

	// 이전 판의 세션이 남아 있으면 완전히 지운 뒤 다음 틱에 새로 만든다
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		const EOnlineSessionState::Type State = Sessions->GetSessionState(NAME_GameSession);
		UE_LOG(LogVendingTower, Log, TEXT("[Session] 기존 세션 감지 (상태 %s) → 제거 후 생성"), EOnlineSessionState::ToString(State));
		AfterDestroy = EAfterDestroy::Create;
		ActiveOp = EActiveOp::Destroying;

		if (State == EOnlineSessionState::Destroying)
		{
			// 이미 제거 중이면 중복 DestroySession 호출 대신 잠깐 기다렸다 생성 시도
			ScheduleDeferredAction(0.25f, [this]()
			{
				if (AfterDestroy == EAfterDestroy::Create)
				{
					AfterDestroy = EAfterDestroy::None;
					StartCreate();
				}
			});
			return;
		}

		if (DestroyHandle.IsValid())
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
			DestroyHandle.Reset();
		}
		DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
			FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
		if (!Sessions->DestroySession(NAME_GameSession))
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
			DestroyHandle.Reset();
			AfterDestroy = EAfterDestroy::None;
			Fail(LOCTEXT("DestroyFailed", "이전 방을 지우지 못했습니다. 잠시 후 다시 시도해 주세요").ToString());
		}
		return;
	}

	StartCreate();
}

void UVTSessionSubsystem::StartCreate()
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	const ULocalPlayer* LocalPlayer = GetGameInstance() ? GetGameInstance()->GetFirstGamePlayer() : nullptr;
	if (!Sessions.IsValid() || !LocalPlayer)
	{
		Fail(LOCTEXT("NoLocalPlayer", "방을 만들 수 없습니다 (로컬 플레이어 없음)").ToString());
		return;
	}

	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		const EOnlineSessionState::Type State = Sessions->GetSessionState(NAME_GameSession);
		if (State == EOnlineSessionState::Creating || State == EOnlineSessionState::Destroying)
		{
			Fail(LOCTEXT("Busy", "이전 방 작업이 아직 끝나지 않았습니다. 잠시 후 다시 시도해 주세요").ToString());
			return;
		}
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = !IsUsingSteam();
	Settings.NumPublicConnections = ActiveRoomOptions.GetEffectiveMaxPlayers();
	Settings.bShouldAdvertise = true;
	Settings.bUsesPresence = true;
	Settings.bAllowJoinViaPresence = true;
	Settings.bUseLobbiesIfAvailable = true;
	// 대기실 동안은 참가 가능으로 둔다. false 면 스팀 OSS 가 인원이 바뀔 때마다(FillMembersFromLobbyData)
	// 로비를 참가 불가로 바꿔서, 1:1:1 방이 2/3 이 되는 순간 방찾기 목록에서 사라진다.
	// 판이 시작되면 SetMatchInProgress(true) 가 다시 false 로 바꿔 난입을 막는다.
	Settings.bAllowJoinInProgress = true;
	Settings.Set(GameKey, GameValue, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(RoomNameKey, ActiveRoomOptions.RoomName, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(QuickMatchKey, ActiveRoomOptions.bQuickMatch ? 1 : 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(InProgressKey, 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(ArenaKey, ActiveRoomOptions.ArenaIndex, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);

	if (CreateHandle.IsValid())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		CreateHandle.Reset();
	}
	ActiveOp = EActiveOp::Creating;
	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleCreateComplete));

	UE_LOG(LogVendingTower, Log, TEXT("[Session] 방 생성 요청: %s (Max=%d, LAN=%d, Steam=%d)"),
		*ActiveRoomOptions.RoomName, Settings.NumPublicConnections, Settings.bIsLANMatch ? 1 : 0, IsUsingSteam() ? 1 : 0);

	if (!Sessions->CreateSession(LocalPlayer->GetControllerId(), NAME_GameSession, Settings))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		CreateHandle.Reset();
		if (!bCreateRetryUsed)
		{
			bCreateRetryUsed = true;
			UE_LOG(LogVendingTower, Warning, TEXT("[Session] CreateSession 즉시 거절됨 → 정리 후 1회 재시도"));
			if (Sessions->GetNamedSession(NAME_GameSession))
			{
				AfterDestroy = EAfterDestroy::Create;
				ActiveOp = EActiveOp::Destroying;
				DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
					FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
				if (Sessions->DestroySession(NAME_GameSession))
				{
					return;
				}
				Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
				DestroyHandle.Reset();
				AfterDestroy = EAfterDestroy::None;
			}
			ScheduleDeferredAction(0.4f, [this]() { StartCreate(); });
			return;
		}
		Fail(LOCTEXT("CreateRejected", "방 만들기 요청이 거절되었습니다").ToString());
	}
}

void UVTSessionSubsystem::HandleCreateComplete(FName SessionName, bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		if (CreateHandle.IsValid())
		{
			Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		}
	}
	CreateHandle.Reset();

	if (!bOk)
	{
		if (!bCreateRetryUsed)
		{
			bCreateRetryUsed = true;
			UE_LOG(LogVendingTower, Warning, TEXT("[Session] CreateSession 실패 → 0.4초 뒤 1회 재시도"));
			if (IOnlineSessionPtr Sessions = GetSessionInterface())
			{
				if (Sessions->GetNamedSession(NAME_GameSession))
				{
					AfterDestroy = EAfterDestroy::Create;
					ActiveOp = EActiveOp::Destroying;
					if (DestroyHandle.IsValid())
					{
						Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
						DestroyHandle.Reset();
					}
					DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
						FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
					if (Sessions->DestroySession(NAME_GameSession))
					{
						return;
					}
					Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
					DestroyHandle.Reset();
					AfterDestroy = EAfterDestroy::None;
				}
			}
			ActiveOp = EActiveOp::Creating;
			ScheduleDeferredAction(0.4f, [this]() { StartCreate(); });
			return;
		}
		Fail(LOCTEXT("CreateFailed", "방을 만들지 못했습니다. 네트워크/Steam 상태를 확인 후 다시 시도해 주세요").ToString());
		return;
	}

	ActiveOp = EActiveOp::None;
	bSessionStarted = false;
	const FString Options = BuildListenOptions(ActiveRoomOptions);
	const FString TargetMap = GetArenaPath(ActiveRoomOptions.ArenaIndex);
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 방 생성 완료 (%s) → %s?%s"), *ActiveRoomOptions.RoomName, *TargetMap, *Options);
	OnMatchCreated.Broadcast();

	TWeakObjectPtr<UGameInstance> WeakGI = GetGameInstance();
	TWeakObjectPtr<UVTSessionSubsystem> WeakThis(this);
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(LOCTEXT("LoadingArena", "아레나 불러오는 중..."), TargetMap, [WeakGI, WeakThis, TargetMap, Options]()
		{
			UWorld* World = WeakGI.IsValid() ? WeakGI->GetWorld() : nullptr;
			if (!World)
			{
				if (UVTSessionSubsystem* Self = WeakThis.Get())
				{
					if (UVTLoadingSubsystem* Load = Self->GetGameInstance() ? Self->GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
					{
						Load->CancelTravel();
					}
					Self->Fail(LOCTEXT("OpenFailed", "아레나 월드를 열지 못했습니다").ToString());
				}
				return;
			}
			CancelStalePendingConnection(World);
			UGameplayStatics::OpenLevel(World, FName(*TargetMap), true, Options);
		});
		return;
	}
	if (UWorld* World = GetWorld())
	{
		CancelStalePendingConnection(World);
		UGameplayStatics::OpenLevel(World, FName(*TargetMap), true, Options);
	}
	else
	{
		Fail(LOCTEXT("OpenFailed", "아레나 월드를 열지 못했습니다").ToString());
	}
}

void UVTSessionSubsystem::SetMatchInProgress(bool bInProgress)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid() || !Sessions->GetNamedSession(NAME_GameSession))
	{
		return;
	}

	if (FOnlineSessionSettings* Settings = Sessions->GetSessionSettings(NAME_GameSession))
	{
		Settings->Set(InProgressKey, bInProgress ? 1 : 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Settings->bAllowJoinInProgress = !bInProgress;
		Sessions->UpdateSession(NAME_GameSession, *Settings, true);
	}

	if (bInProgress && !bSessionStarted)
	{
		bSessionStarted = Sessions->StartSession(NAME_GameSession);
	}
	else if (!bInProgress && bSessionStarted)
	{
		Sessions->EndSession(NAME_GameSession);
		bSessionStarted = false;
	}
}

// ---------------------------------------------------------------- 찾기

void UVTSessionSubsystem::FindMatches()
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	const ULocalPlayer* LocalPlayer = GetGameInstance() ? GetGameInstance()->GetFirstGamePlayer() : nullptr;
	if (!Sessions.IsValid() || !LocalPlayer)
	{
		Fail(LOCTEXT("NoService", "온라인 서비스를 찾을 수 없습니다").ToString());
		return;
	}

	LastSearch = MakeShared<FOnlineSessionSearch>();
	LastSearch->bIsLanQuery = !IsUsingSteam();
	LastSearch->MaxSearchResults = 100;
	LastSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
	// 스팀이 서버에서 우리 게임 방만 골라 주게 한다. 480(Spacewar)은 남의 로비가 수천 개라
	// 받아 온 뒤에 거르면 스팀이 잘라 주는 결과(약 50개) 밖으로 우리 방이 밀려 목록에서 사라진다.
	if (!LastSearch->bIsLanQuery)
	{
		LastSearch->QuerySettings.Set(GameKey, GameValue, EOnlineComparisonOp::Equals);
	}

	if (FindHandle.IsValid())
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		FindHandle.Reset();
	}
	ActiveOp = EActiveOp::Finding;
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::HandleFindComplete));

	if (!Sessions->FindSessions(LocalPlayer->GetControllerId(), LastSearch.ToSharedRef()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		FindHandle.Reset();
		Fail(LOCTEXT("FindRejected", "방 찾기 요청이 거절되었습니다").ToString());
	}
}

void UVTSessionSubsystem::HandleFindComplete(bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		if (FindHandle.IsValid())
		{
			Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		}
	}
	FindHandle.Reset();
	ActiveOp = EActiveOp::None;

	if (!bOk || !LastSearch.IsValid())
	{
		Fail(LOCTEXT("FindFailed", "방을 찾지 못했습니다").ToString());
		return;
	}

	TArray<FVTMatchInfo> Matches;
	const TArray<FOnlineSessionSearchResult>& Results = LastSearch->SearchResults;
	for (int32 i = 0; i < Results.Num(); ++i)
	{
		const FOnlineSessionSearchResult& Result = Results[i];

		FString Game;
		if (!Result.Session.SessionSettings.Get(GameKey, Game) || Game != GameValue)
		{
			continue; // 다른 게임의 방
		}

		const int32 Max = Result.Session.SessionSettings.NumPublicConnections;
		const int32 Open = Result.Session.NumOpenPublicConnections;

		FVTMatchInfo Info;
		Info.Index = i;
		Info.HostName = Result.Session.OwningUserName;
		if (Info.HostName.IsEmpty())
		{
			Info.HostName = LOCTEXT("Host", "방장").ToString();
		}
		if (!Result.Session.SessionSettings.Get(RoomNameKey, Info.RoomName) || Info.RoomName.IsEmpty())
		{
			Info.RoomName = FText::Format(LOCTEXT("RoomOf", "{0}의 방"), FText::FromString(Info.HostName)).ToString();
		}
		int32 QuickFlag = 0;
		Result.Session.SessionSettings.Get(QuickMatchKey, QuickFlag);
		Info.bQuickMatch = QuickFlag != 0;

		int32 InProgressFlag = 0;
		Result.Session.SessionSettings.Get(InProgressKey, InProgressFlag);
		Info.bInProgress = InProgressFlag != 0;

		Result.Session.SessionSettings.Get(ArenaKey, Info.ArenaIndex);

		Info.MaxPlayers = Max;
		Info.CurrentPlayers = FMath::Clamp(Max - Open, 0, Max);
		Info.PingMs = Result.PingInMs;
		Matches.Add(Info);
	}

	LastMatches = Matches;
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 검색 결과 %d개 중 우리 방 %d개"), Results.Num(), Matches.Num());
	OnMatchesFound.Broadcast(Matches);
}

// ---------------------------------------------------------------- 참가

void UVTSessionSubsystem::JoinMatch(int32 Index)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid() || !LastSearch.IsValid() || !LastSearch->SearchResults.IsValidIndex(Index))
	{
		Fail(LOCTEXT("NoRoom", "참가할 방이 없습니다. 다시 찾아 주세요").ToString());
		return;
	}

	if (ActiveOp == EActiveOp::Joining || ActiveOp == EActiveOp::Destroying)
	{
		return;
	}

	bJoiningInvite = false;
	JoinResult(FOnlineSessionSearchResult(LastSearch->SearchResults[Index]));
}

void UVTSessionSubsystem::JoinResult(const FOnlineSessionSearchResult& Result)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		Fail(LOCTEXT("NoService", "온라인 서비스를 찾을 수 없습니다").ToString());
		return;
	}
	bSessionStarted = false;
	JoiningArena = 0;
	Result.Session.SessionSettings.Get(ArenaKey, JoiningArena);
	const EOnlineSessionState::Type State = Sessions->GetSessionState(NAME_GameSession);
	if (State == EOnlineSessionState::NoSession)
	{
		StartJoin(Result);
		return;
	}
	if (State == EOnlineSessionState::Destroying)
	{
		Fail(LOCTEXT("Cleaning", "이전 방을 정리 중입니다. 잠시 후 다시 시도해 주세요").ToString());
		return;
	}

	ActiveOp = EActiveOp::Joining;
	const auto OnDestroyed = FOnDestroySessionCompleteDelegate::CreateWeakLambda(this, [this, Result](FName, bool bOk)
	{
		if (ActiveOp != EActiveOp::Joining)
		{
			return;
		}
		if (bOk)
		{
			StartJoin(Result);
		}
		else
		{
			Fail(LOCTEXT("CleanFailed", "이전 방을 정리하지 못했습니다. 잠시 후 다시 시도해 주세요").ToString());
		}
	});
	if (!Sessions->DestroySession(NAME_GameSession, OnDestroyed) && ActiveOp == EActiveOp::Joining)
	{
		Fail(LOCTEXT("CleanFailed", "이전 방을 정리하지 못했습니다. 잠시 후 다시 시도해 주세요").ToString());
	}
}

void UVTSessionSubsystem::StartJoin(const FOnlineSessionSearchResult& Result)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	const ULocalPlayer* LocalPlayer = GetGameInstance() ? GetGameInstance()->GetFirstGamePlayer() : nullptr;
	if (!Sessions.IsValid() || !LocalPlayer)
	{
		Fail(LOCTEXT("NoRoom", "참가할 방이 없습니다. 다시 찾아 주세요").ToString());
		return;
	}
	if (JoinHandle.IsValid())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		JoinHandle.Reset();
	}
	ActiveOp = EActiveOp::Joining;
	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleJoinComplete));

	if (!Sessions->JoinSession(LocalPlayer->GetControllerId(), NAME_GameSession, Result) && JoinHandle.IsValid())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		JoinHandle.Reset();
		Fail(LOCTEXT("JoinRejected", "참가 요청이 거절되었습니다").ToString());
	}
}

void UVTSessionSubsystem::HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions.IsValid() && JoinHandle.IsValid())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	}
	JoinHandle.Reset();
	ActiveOp = EActiveOp::None;

	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		Fail(Result == EOnJoinSessionCompleteResult::SessionIsFull
			? LOCTEXT("RoomFull", "방이 꽉 찼습니다").ToString()
			: LOCTEXT("JoinFailed", "방에 참가하지 못했습니다").ToString());
		return;
	}

	FString Address;
	if (!Sessions.IsValid() || !Sessions->GetResolvedConnectString(SessionName, Address))
	{
		Fail(LOCTEXT("NoAddress", "방장 주소를 얻지 못했습니다").ToString());
		return;
	}

	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!PC)
	{
		Fail(LOCTEXT("NoController", "플레이어 컨트롤러가 없습니다").ToString());
		return;
	}

	bJoiningInvite = false;
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 참가 완료 → %s 로 이동"), *Address);
	TWeakObjectPtr<UGameInstance> WeakGI = GetGameInstance();
	TWeakObjectPtr<UVTSessionSubsystem> WeakThis(this);
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(LOCTEXT("Joining", "방에 참가하는 중..."), GetArenaPath(JoiningArena), [WeakGI, WeakThis, Address]()
		{
			APlayerController* TargetPC = WeakGI.IsValid() ? WeakGI->GetFirstLocalPlayerController() : nullptr;
			if (!TargetPC)
			{
				if (UVTSessionSubsystem* Self = WeakThis.Get())
				{
					if (UVTLoadingSubsystem* Load = Self->GetGameInstance() ? Self->GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
					{
						Load->CancelTravel();
					}
					Self->Fail(LOCTEXT("NoController", "플레이어 컨트롤러가 없습니다").ToString());
				}
				return;
			}
			TargetPC->ClientTravel(Address, TRAVEL_Absolute);
		});
		return;
	}
	PC->ClientTravel(Address, TRAVEL_Absolute);
}

// ---------------------------------------------------------------- 친구 초대

bool UVTSessionSubsystem::CanInviteFriends() const
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	return IsUsingSteam() && Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession);
}

void UVTSessionSubsystem::ReadFriends()
{
	FriendIds.Reset();
	const IOnlineSubsystem* Online = Online::GetSubsystem(GetWorld());
	const IOnlineFriendsPtr Friends = Online ? Online->GetFriendsInterface() : nullptr;
	if (!Friends.IsValid())
	{
		OnFriendsRead.Broadcast(TArray<FVTFriendInfo>());
		return;
	}
	Friends->ReadFriendsList(0, EFriendsLists::ToString(EFriendsLists::OnlinePlayers), FOnReadFriendsListComplete::CreateWeakLambda(this,
		[this](int32 LocalUserNum, bool bOk, const FString& ListName, const FString& Error)
		{
			TArray<TSharedRef<FOnlineFriend>> Found;
			const IOnlineSubsystem* Service = Online::GetSubsystem(GetWorld());
			if (const IOnlineFriendsPtr List = Service ? Service->GetFriendsInterface() : nullptr; bOk && List)
			{
				List->GetFriendsList(LocalUserNum, ListName, Found);
			}
			Found.Sort([](const TSharedRef<FOnlineFriend>& A, const TSharedRef<FOnlineFriend>& B)
			{
				const bool bA = A->GetPresence().bIsPlayingThisGame, bB = B->GetPresence().bIsPlayingThisGame;
				return bA != bB ? bA : A->GetDisplayName() < B->GetDisplayName();
			});
			FriendIds.Reset();
			TArray<FVTFriendInfo> Infos;
			for (const TSharedRef<FOnlineFriend>& Friend : Found)
			{
				FriendIds.Add(Friend->GetUserId());
				Infos.Add({ Friend->GetDisplayName(), Friend->GetPresence().bIsPlayingThisGame != 0 });
			}
			UE_LOG(LogVendingTower, Log, TEXT("[Session] 접속 중인 친구 %d명 (성공 %d)"), Infos.Num(), bOk ? 1 : 0);
			OnFriendsRead.Broadcast(Infos);
		}));
}

bool UVTSessionSubsystem::InviteFriend(int32 Index)
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	const bool bSent = CanInviteFriends() && FriendIds.IsValidIndex(Index)
		&& Sessions->SendSessionInviteToFriend(0, NAME_GameSession, *FriendIds[Index]);
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 친구 초대 %s"), bSent ? TEXT("보냄") : TEXT("실패"));
	return bSent;
}

void UVTSessionSubsystem::HandleInviteAccepted(const bool bOk, const int32 UserIndex, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Result)
{
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 초대를 수락함 (찾음 %d)"), bOk ? 1 : 0);
	FString Game;
	if (!bOk || !Result.IsValid() || !Result.Session.SessionSettings.Get(GameKey, Game) || Game != GameValue)
	{
		Fail(LOCTEXT("InviteGone", "초대받은 방을 찾을 수 없습니다").ToString());
		return;
	}
	// 아래 둘은 지금 있는 방을 떠나기 전에 거른다
	int32 InProgress = 0;
	Result.Session.SessionSettings.Get(InProgressKey, InProgress);
	if (InProgress != 0)
	{
		Fail(LOCTEXT("InviteStarted", "초대받은 방은 이미 경기 중입니다").ToString());
		return;
	}
	if (Result.Session.NumOpenPublicConnections <= 0)
	{
		Fail(LOCTEXT("RoomFull", "방이 꽉 찼습니다").ToString());
		return;
	}
	JoinInvited(Result, 40);
}

void UVTSessionSubsystem::JoinInvited(const FOnlineSessionSearchResult& Result, int32 TriesLeft)
{
	// 초대로 게임이 막 켜진 경우: 메뉴가 뜰 때까지 기다린다. 방을 만들거나 옮기는 중이어도 끝난 뒤에
	const UVTLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>();
	if (!GetGameInstance()->GetFirstLocalPlayerController() || ActiveOp != EActiveOp::None || (Loading && Loading->IsLoadingVisible()))
	{
		if (TriesLeft > 0)
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Result, TriesLeft](float)
			{
				JoinInvited(Result, TriesLeft - 1);
				return false;
			}), 0.5f);
		}
		return;
	}
	bJoiningInvite = true;
	ActiveRoomOptions = FVTRoomCreateOptions();
	JoinResult(Result);
}

// ---------------------------------------------------------------- 나가기

void UVTSessionSubsystem::StartTutorial()
{
	CancelDeferredAction();
	ActiveRoomOptions = FVTRoomCreateOptions();
	const FString TargetMap = GetArenaPath(0);
	TWeakObjectPtr<UGameInstance> WeakGI = GetGameInstance();
	const auto Open = [WeakGI, TargetMap]()
	{
		if (UWorld* World = WeakGI.IsValid() ? WeakGI->GetWorld() : nullptr)
		{
			CancelStalePendingConnection(World);
			UGameplayStatics::OpenLevel(World, FName(*TargetMap), true, TEXT("Tutorial=1"));
		}
	};
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(LOCTEXT("LoadingTutorial", "튜토리얼 준비 중..."), TargetMap, Open);
		return;
	}
	Open();
}

void UVTSessionSubsystem::LeaveMatch()
{
	CancelDeferredAction();
	ActiveRoomOptions = FVTRoomCreateOptions();
	bSessionStarted = false;

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
	{
		AfterDestroy = EAfterDestroy::MainMenu;
		ActiveOp = EActiveOp::Destroying;
		if (DestroyHandle.IsValid())
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
			DestroyHandle.Reset();
		}
		DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
			FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
		if (Sessions->DestroySession(NAME_GameSession))
		{
			return; // 지워지면 HandleDestroyComplete 에서 이동
		}
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
		DestroyHandle.Reset();
		AfterDestroy = EAfterDestroy::None;
		ActiveOp = EActiveOp::None;
	}

	TravelToMainMenu();
}

void UVTSessionSubsystem::HandleDestroyComplete(FName SessionName, bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		if (DestroyHandle.IsValid())
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
		}
	}
	DestroyHandle.Reset();

	const EAfterDestroy Next = AfterDestroy;
	AfterDestroy = EAfterDestroy::None;
	ActiveOp = EActiveOp::None;

	switch (Next)
	{
	case EAfterDestroy::Create:
		if (!bOk)
		{
			Fail(LOCTEXT("CleanFailed", "이전 방을 정리하지 못했습니다. 잠시 후 다시 시도해 주세요").ToString());
			return;
		}
		// OSS 가 세션 정리를 완전히 끝낼 수 있게 다음 틱으로 지연해 생성한다
		ActiveOp = EActiveOp::Creating;
		ScheduleDeferredAction(0.10f, [this]() { StartCreate(); });
		break;
	case EAfterDestroy::MainMenu:
		TravelToMainMenu();
		break;
	default:
		break;
	}
}

void UVTSessionSubsystem::TravelToMainMenu()
{
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 메인 메뉴로 이동"));
	TWeakObjectPtr<UGameInstance> WeakGI = GetGameInstance();
	const FString TargetMap = MainMenuMap;
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(LOCTEXT("BackToMenu", "메인 메뉴로 돌아가는 중..."), TargetMap, [WeakGI, TargetMap]()
		{
			if (UWorld* World = WeakGI.IsValid() ? WeakGI->GetWorld() : nullptr)
			{
				CancelStalePendingConnection(World);
				UGameplayStatics::OpenLevel(World, FName(*TargetMap), true);
			}
		});
		return;
	}
	if (UWorld* World = GetWorld())
	{
		CancelStalePendingConnection(World);
		UGameplayStatics::OpenLevel(World, FName(*MainMenuMap), true);
	}
}

#undef LOCTEXT_NAMESPACE
