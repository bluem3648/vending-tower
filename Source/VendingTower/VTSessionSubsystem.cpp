#include "VTSessionSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "VTLoadingSubsystem.h"
#include "VendingTower.h"

const FName UVTSessionSubsystem::GameKey(TEXT("GAME"));
const FString UVTSessionSubsystem::GameValue(TEXT("VendingTower"));
const FName UVTSessionSubsystem::RoomNameKey(TEXT("ROOM_NAME"));
const FName UVTSessionSubsystem::QuickMatchKey(TEXT("QUICK_MATCH"));
const FName UVTSessionSubsystem::InProgressKey(TEXT("IN_PROGRESS"));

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
	return TEXT("플레이어");
}

FString UVTSessionSubsystem::GetDefaultRoomName() const
{
	const FString Nick = GetLocalPlayerDisplayName();
	if (!Nick.IsEmpty() && Nick != TEXT("플레이어"))
	{
		return FString::Printf(TEXT("%s의 방"), *Nick).Left(24);
	}
	return TEXT("자판기 타워 대결");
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
	FString Params = FString::Printf(TEXT("listen?Players=%d"), Options.GetEffectiveMaxPlayers());
	if (Options.bQuickMatch)
	{
		Params += TEXT("?Explore=5?Stack=8?Fight=60?Result=6");
	}
	return Params;
}

void UVTSessionSubsystem::Fail(const FString& Reason)
{
	UE_LOG(LogVendingTower, Warning, TEXT("[Session] 실패: %s"), *Reason);
	OnSessionFailed.Broadcast(Reason);
}

// ---------------------------------------------------------------- 만들기

void UVTSessionSubsystem::CreateMatch()
{
	CreateMatchWithOptions(FVTRoomCreateOptions());
}

void UVTSessionSubsystem::CreateMatchWithOptions(const FVTRoomCreateOptions& Options)
{
	ActiveRoomOptions = Options;
	ActiveRoomOptions.MaxPlayers = Options.GetEffectiveMaxPlayers();
	ActiveRoomOptions.bSoloPractice = (ActiveRoomOptions.MaxPlayers == 1);
	ActiveRoomOptions.RoomName = SanitizeRoomName(Options.RoomName, GetDefaultRoomName());

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions.IsValid())
	{
		Fail(TEXT("온라인 서비스를 찾을 수 없습니다"));
		return;
	}

	// 이전 판의 세션이 남아 있으면 지우고 나서 만든다
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		AfterDestroy = EAfterDestroy::Create;
		DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
			FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
		if (!Sessions->DestroySession(NAME_GameSession))
		{
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
			AfterDestroy = EAfterDestroy::None;
			Fail(TEXT("이전 방을 지우지 못했습니다"));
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
		Fail(TEXT("방을 만들 수 없습니다 (로컬 플레이어 없음)"));
		return;
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = !IsUsingSteam();
	Settings.NumPublicConnections = ActiveRoomOptions.GetEffectiveMaxPlayers();
	Settings.bShouldAdvertise = true;
	Settings.bUsesPresence = true;
	Settings.bAllowJoinViaPresence = true;
	Settings.bUseLobbiesIfAvailable = true;
	Settings.bAllowJoinInProgress = false;
	Settings.Set(GameKey, GameValue, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(RoomNameKey, ActiveRoomOptions.RoomName, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(QuickMatchKey, ActiveRoomOptions.bQuickMatch ? 1 : 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(InProgressKey, 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);

	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleCreateComplete));

	if (!Sessions->CreateSession(LocalPlayer->GetControllerId(), NAME_GameSession, Settings))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		Fail(TEXT("방 만들기 요청이 거절되었습니다"));
	}
}

void UVTSessionSubsystem::HandleCreateComplete(FName SessionName, bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	}

	if (!bOk)
	{
		Fail(TEXT("방을 만들지 못했습니다"));
		return;
	}

	bSessionStarted = false;
	const FString Options = BuildListenOptions(ActiveRoomOptions);
	UE_LOG(LogVendingTower, Log, TEXT("[Session] 방 생성 완료 (%s) → %s?%s"), *ActiveRoomOptions.RoomName, *ArenaMap, *Options);
	OnMatchCreated.Broadcast();

	TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
	const FString TargetMap = ArenaMap;
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(FText::FromString(TEXT("아레나 불러오는 중...")), TargetMap, [WeakWorld, TargetMap, Options]()
		{
			if (UWorld* World = WeakWorld.Get())
			{
				UGameplayStatics::OpenLevel(World, FName(*TargetMap), true, Options);
			}
		});
		return;
	}
	UGameplayStatics::OpenLevel(GetWorld(), FName(*ArenaMap), true, Options);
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
		Fail(TEXT("온라인 서비스를 찾을 수 없습니다"));
		return;
	}

	LastSearch = MakeShared<FOnlineSessionSearch>();
	LastSearch->bIsLanQuery = !IsUsingSteam();
	LastSearch->MaxSearchResults = 100; // 480 은 남의 방이 많이 섞이므로 넉넉히
	LastSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);

	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::HandleFindComplete));

	if (!Sessions->FindSessions(LocalPlayer->GetControllerId(), LastSearch.ToSharedRef()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		Fail(TEXT("방 찾기 요청이 거절되었습니다"));
	}
}

void UVTSessionSubsystem::HandleFindComplete(bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}

	if (!bOk || !LastSearch.IsValid())
	{
		Fail(TEXT("방을 찾지 못했습니다"));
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
			Info.HostName = TEXT("방장");
		}
		if (!Result.Session.SessionSettings.Get(RoomNameKey, Info.RoomName) || Info.RoomName.IsEmpty())
		{
			Info.RoomName = FString::Printf(TEXT("%s의 방"), *Info.HostName);
		}
		int32 QuickFlag = 0;
		Result.Session.SessionSettings.Get(QuickMatchKey, QuickFlag);
		Info.bQuickMatch = QuickFlag != 0;

		int32 InProgressFlag = 0;
		Result.Session.SessionSettings.Get(InProgressKey, InProgressFlag);
		Info.bInProgress = InProgressFlag != 0;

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
	const ULocalPlayer* LocalPlayer = GetGameInstance() ? GetGameInstance()->GetFirstGamePlayer() : nullptr;
	if (!Sessions.IsValid() || !LocalPlayer || !LastSearch.IsValid() || !LastSearch->SearchResults.IsValidIndex(Index))
	{
		Fail(TEXT("참가할 방이 없습니다. 다시 찾아 주세요"));
		return;
	}

	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleJoinComplete));

	if (!Sessions->JoinSession(LocalPlayer->GetControllerId(), NAME_GameSession, LastSearch->SearchResults[Index]))
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		Fail(TEXT("참가 요청이 거절되었습니다"));
	}
}

void UVTSessionSubsystem::HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions.IsValid())
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	}

	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		Fail(Result == EOnJoinSessionCompleteResult::SessionIsFull
			? TEXT("방이 꽉 찼습니다")
			: TEXT("방에 참가하지 못했습니다"));
		return;
	}

	FString Address;
	if (!Sessions.IsValid() || !Sessions->GetResolvedConnectString(SessionName, Address))
	{
		Fail(TEXT("방장 주소를 얻지 못했습니다"));
		return;
	}

	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!PC)
	{
		Fail(TEXT("플레이어 컨트롤러가 없습니다"));
		return;
	}

	UE_LOG(LogVendingTower, Log, TEXT("[Session] 참가 완료 → %s 로 이동"), *Address);
	TWeakObjectPtr<APlayerController> WeakPC = PC;
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(FText::FromString(TEXT("방에 참가하는 중...")), ArenaMap, [WeakPC, Address]()
		{
			if (APlayerController* TargetPC = WeakPC.Get())
			{
				TargetPC->ClientTravel(Address, TRAVEL_Absolute);
			}
		});
		return;
	}
	PC->ClientTravel(Address, TRAVEL_Absolute);
}

// ---------------------------------------------------------------- 나가기

void UVTSessionSubsystem::LeaveMatch()
{
	ActiveRoomOptions = FVTRoomCreateOptions();
	bSessionStarted = false;

	IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
	{
		AfterDestroy = EAfterDestroy::MainMenu;
		DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
			FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleDestroyComplete));
		if (Sessions->DestroySession(NAME_GameSession))
		{
			return; // 지워지면 HandleDestroyComplete 에서 이동
		}
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
		AfterDestroy = EAfterDestroy::None;
	}

	TravelToMainMenu();
}

void UVTSessionSubsystem::HandleDestroyComplete(FName SessionName, bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
	}

	const EAfterDestroy Next = AfterDestroy;
	AfterDestroy = EAfterDestroy::None;

	switch (Next)
	{
	case EAfterDestroy::Create:
		StartCreate();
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
	TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
	const FString TargetMap = MainMenuMap;
	if (UVTLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UVTLoadingSubsystem>() : nullptr)
	{
		Loading->BeginTravel(FText::FromString(TEXT("메인 메뉴로 돌아가는 중...")), TargetMap, [WeakWorld, TargetMap]()
		{
			if (UWorld* World = WeakWorld.Get())
			{
				UGameplayStatics::OpenLevel(World, FName(*TargetMap), true);
			}
		});
		return;
	}
	UGameplayStatics::OpenLevel(GetWorld(), FName(*MainMenuMap), true);
}
