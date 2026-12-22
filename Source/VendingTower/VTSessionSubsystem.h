#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "VTTypes.h"
#include "VTSessionSubsystem.generated.h"

class FOnlineSessionSearch;
class FOnlineSessionSearchResult;

/** 고를 수 있는 매치 맵 하나. 목록은 UVTSessionSubsystem::GetArenas */
struct FVTArenaInfo
{
	FText Name;
	FString Map;
	/** 방 만들기 창의 맵 사진 (/Game/VendingTower/UI, 원본은 Art/Source/UI) */
	FString Picture;
};

/** 방 만들기 설정 */
USTRUCT(BlueprintType, meta = (DisplayName = "F_VT_RoomCreateOptions"))
struct FVTRoomCreateOptions
{
	GENERATED_BODY()

	/** 방 이름 (비워 두면 기본 이름 사용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT")
	FString RoomName;

	/** 최대 인원 (1: 혼자 연습, 2: 1대1, 3: 1대1대1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT", meta = (ClampMin = "1", ClampMax = "3"))
	int32 MaxPlayers = 2;

	/** true 면 1명 혼자 연습 모드 (하위 호환용, MaxPlayers=1 과 동일) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT")
	bool bSoloPractice = false;

	/** true 면 빠른 한 판 (탐색 5초 / 쌓기 8초 / 싸움 60초 / 결과 6초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT")
	bool bQuickMatch = false;

	/** 혼자(MaxPlayers=1)일 때 함께 싸울 AI 수 (0: 연습, 1~2: AI 대전) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT", meta = (ClampMin = "0", ClampMax = "2"))
	int32 BotCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT")
	EVTBotLevel BotLevel = EVTBotLevel::Normal;

	/** 매치 맵 (UVTSessionSubsystem::GetArenas 의 번호, 0: 컨테이너 골목) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VT", meta = (ClampMin = "0"))
	int32 ArenaIndex = 0;

	int32 GetEffectiveBotCount() const
	{
		return GetEffectiveMaxPlayers() == 1 ? FMath::Clamp(BotCount, 0, 2) : 0;
	}

	/** 실제 적용할 사람 최대 인원 (1~3). AI 는 세지 않는다 */
	int32 GetEffectiveMaxPlayers() const
	{
		return bSoloPractice ? 1 : FMath::Clamp(MaxPlayers, 1, 3);
	}
};

/** 방 찾기 결과 한 줄 */
USTRUCT(BlueprintType, meta = (DisplayName = "F_VT_MatchInfo"))
struct FVTMatchInfo
{
	GENERATED_BODY()

	/** JoinMatch 에 넘길 번호 */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 Index = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	FString RoomName;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	FString HostName;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 CurrentPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 PingMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	bool bQuickMatch = false;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	bool bInProgress = false;

	/** 방의 매치 맵 (UVTSessionSubsystem::GetArenas 의 번호) */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 ArenaIndex = 0;
};

/** 초대할 수 있는 Steam 친구 한 명 */
struct FVTFriendInfo
{
	FString Name;
	bool bPlayingThisGame = false;
};
DECLARE_MULTICAST_DELEGATE_OneParam(FVTOnFriendsRead, const TArray<FVTFriendInfo>&);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnMatchesFound, const TArray<FVTMatchInfo>&, Matches);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FVTOnSessionFailed, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FVTOnMatchCreated);

/**
 * Steam 방 만들기·찾기·참가·나가기.
 * 블루프린트에서 Get Game Instance Subsystem 노드로 꺼내 쓴다.
 *
 * 테스트 AppID 480 은 전 세계 테스트 게임이 같이 쓰므로,
 * 방마다 GAME=VendingTower 표식을 붙이고 검색 결과에서 그 표식이 있는 방만 남긴다.
 */
UCLASS(Config = Game)
class VENDINGTOWER_API UVTSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 기본 옵션으로 세션을 만들고 ArenaMap 을 리슨 서버로 연다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void CreateMatch();

	/** 지정한 방 옵션으로 세션을 만들고 ArenaMap 을 리슨 서버로 연다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void CreateMatchWithOptions(const FVTRoomCreateOptions& Options);

	/** 우리 게임 방만 골라 OnMatchesFound 로 돌려준다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void FindMatches();

	/** FindMatches 결과의 Index 번째 방에 참가한다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void JoinMatch(int32 Index);

	/** 지금 있는 방에 Steam 친구를 부를 수 있는지 (Steam 으로 만든 방에 있을 때만) */
	bool CanInviteFriends() const;
	/** 접속 중인 친구를 읽어 OnFriendsRead 로 알린다. 이 게임을 하는 친구가 먼저 */
	void ReadFriends();
	/** ReadFriends 결과의 Index 번째 친구에게 초대를 보낸다. 받은 친구가 누르면 바로 이 방으로 온다 */
	bool InviteFriend(int32 Index);
	FVTOnFriendsRead OnFriendsRead;

	/** 메인 메뉴로 쫓겨난 이유 (초대받은 방에 못 들어갔을 때). 읽으면 비워진다 */
	FString TakeNotice() { return MoveTemp(Notice); }

	/** 세션을 지우고 메인 메뉴로 돌아간다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void LeaveMatch();

	/** 혼자 하는 튜토리얼 한 판을 연다 (세션 없이, 기본 맵) */
	void StartTutorial();

	/** 매치 시작/종료(방 복귀) 상태를 세션 광고에 반영한다 (방장 전용) */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void SetMatchInProgress(bool bInProgress);

	/** 현재 방장이 만든 방 옵션 */
	UFUNCTION(BlueprintPure, Category = "VT|Session")
	const FVTRoomCreateOptions& GetActiveRoomOptions() const { return ActiveRoomOptions; }

	/** 방 이름이 비었을 때 쓸 기본 이름 */
	UFUNCTION(BlueprintPure, Category = "VT|Session")
	FString GetDefaultRoomName() const;

	/** 로컬 플레이어 표시 이름 */
	UFUNCTION(BlueprintPure, Category = "VT|Session")
	FString GetLocalPlayerDisplayName() const;

	/** 현재 검색 결과의 방 목록 사본 */
	const TArray<FVTMatchInfo>& GetLastMatches() const { return LastMatches; }

	UPROPERTY(BlueprintAssignable, Category = "VT|Session")
	FVTOnMatchesFound OnMatchesFound;

	UPROPERTY(BlueprintAssignable, Category = "VT|Session")
	FVTOnSessionFailed OnSessionFailed;

	/** 방이 만들어져 아레나로 이동하기 직전 */
	UPROPERTY(BlueprintAssignable, Category = "VT|Session")
	FVTOnMatchCreated OnMatchCreated;

	/** 지금 Steam(또는 다른 온라인 서비스)에 붙어 있는지. 아니면 같은 PC/LAN 용 NULL 서비스다 */
	UFUNCTION(BlueprintPure, Category = "VT|Session")
	bool IsUsingSteam() const;

	/** 방 만들기에서 고를 수 있는 맵. 새 맵은 여기 끝에 추가한다 (번호가 방 검색 정보로 오가므로 순서는 바꾸지 않는다) */
	static const TArray<FVTArenaInfo>& GetArenas();
	/** 번호가 목록 밖이면(버전이 다른 방) "알 수 없는 맵" */
	static FText GetArenaName(int32 ArenaIndex);
	/** 지금 열린 월드가 몇 번 맵인지. 목록에 없으면 INDEX_NONE */
	static int32 FindArenaIndex(const UWorld* World);
	/** 실제로 열 맵 경로. 0 번은 ArenaMap 설정을 따른다 */
	FString GetArenaPath(int32 ArenaIndex) const;

	/** 기본(0 번) 매치 맵. Config/DefaultGame.ini 에서 바꾼다 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "VT|Session")
	FString ArenaMap = TEXT("/Game/VendingTower/Maps/L_Arena");

	/** 매치를 완전히 나갈 때 돌아갈 맵 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "VT|Session")
	FString MainMenuMap = TEXT("/Game/VendingTower/Maps/L_MainMenu");

	/** 검색 결과에서 우리 방을 알아보는 표식 */
	static const FName GameKey;
	static const FString GameValue;
	static const FName RoomNameKey;
	static const FName QuickMatchKey;
	static const FName InProgressKey;
	static const FName ArenaKey;

private:
	IOnlineSessionPtr GetSessionInterface() const;
	void StartCreate();
	void StartJoin(const FOnlineSessionSearchResult& Result);
	/** 지금 있는 방이 있으면 정리하고 Result 방으로 간다 */
	void JoinResult(const FOnlineSessionSearchResult& Result);
	void HandleInviteAccepted(const bool bOk, const int32 UserIndex, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Result);
	void JoinInvited(const FOnlineSessionSearchResult& Result, int32 TriesLeft);
	void ResetFailedConnection();
	void ScheduleDeferredAction(float DelaySeconds, TFunction<void()> Action);
	void CancelDeferredAction();
	void ClearAllSessionDelegates();
	void Fail(const FString& Reason);
	void TravelToMainMenu();
	FString BuildListenOptions(const FVTRoomCreateOptions& Options) const;
	static FString SanitizeRoomName(const FString& RawName, const FString& Fallback);

	void HandleCreateComplete(FName SessionName, bool bOk);
	void HandleFindComplete(bool bOk);
	void HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleDestroyComplete(FName SessionName, bool bOk);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);

	TSharedPtr<FOnlineSessionSearch> LastSearch;
	TArray<FVTMatchInfo> LastMatches;
	FVTRoomCreateOptions ActiveRoomOptions;
	/** 참가하러 가는 방의 맵 (로딩 화면이 미리 읽을 에셋을 고른다) */
	int32 JoiningArena = 0;
	bool bSessionStarted = false;
	bool bCreateRetryUsed = false;

	TArray<FUniqueNetIdRef> FriendIds;
	bool bJoiningInvite = false;
	FString Notice;

	FDelegateHandle InviteHandle;
	FDelegateHandle CreateHandle;
	FDelegateHandle FindHandle;
	FDelegateHandle JoinHandle;
	FDelegateHandle DestroyHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle NetworkFailureHandle;
	FTSTicker::FDelegateHandle DeferredActionHandle;

	/** 이전 세션을 지운 뒤 할 일 */
	enum class EAfterDestroy : uint8 { None, Create, MainMenu };
	EAfterDestroy AfterDestroy = EAfterDestroy::None;

	/** 중복 요청·콜백 충돌 방지용 현재 작업 상태 */
	enum class EActiveOp : uint8 { None, Destroying, Creating, Finding, Joining };
	EActiveOp ActiveOp = EActiveOp::None;
};
