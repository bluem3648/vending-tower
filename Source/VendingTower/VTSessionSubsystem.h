#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "VTSessionSubsystem.generated.h"

class FOnlineSessionSearch;

/** 방 찾기 결과 한 줄 */
USTRUCT(BlueprintType, meta = (DisplayName = "F_VT_MatchInfo"))
struct FVTMatchInfo
{
	GENERATED_BODY()

	/** JoinMatch 에 넘길 번호 */
	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 Index = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	FString HostName;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 CurrentPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "VT")
	int32 PingMs = 0;
};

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
	/** 세션을 만들고, 성공하면 ArenaMap 을 리슨 서버로 연다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void CreateMatch();

	/** 우리 게임 방만 골라 OnMatchesFound 로 돌려준다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void FindMatches();

	/** FindMatches 결과의 Index 번째 방에 참가한다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void JoinMatch(int32 Index);

	/** 세션을 지우고 메인 메뉴로 돌아간다 */
	UFUNCTION(BlueprintCallable, Category = "VT|Session")
	void LeaveMatch();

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

	/** 방장이 여는 매치 맵. Config/DefaultGame.ini 에서 바꾼다 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "VT|Session")
	FString ArenaMap = TEXT("/Game/VendingTower/Maps/L_Arena");

	/** 매치가 끝나거나 나갈 때 돌아갈 맵 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "VT|Session")
	FString MainMenuMap = TEXT("/Game/VendingTower/Maps/L_MainMenu");

	/** 검색 결과에서 우리 방을 알아보는 표식 */
	static const FName GameKey;
	static const FString GameValue;

private:
	IOnlineSessionPtr GetSessionInterface() const;
	void StartCreate();
	void Fail(const FString& Reason);
	void TravelToMainMenu();

	void HandleCreateComplete(FName SessionName, bool bOk);
	void HandleFindComplete(bool bOk);
	void HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleDestroyComplete(FName SessionName, bool bOk);

	TSharedPtr<FOnlineSessionSearch> LastSearch;

	FDelegateHandle CreateHandle;
	FDelegateHandle FindHandle;
	FDelegateHandle JoinHandle;
	FDelegateHandle DestroyHandle;

	/** 이전 세션을 지운 뒤 할 일 */
	enum class EAfterDestroy : uint8 { None, Create, MainMenu };
	EAfterDestroy AfterDestroy = EAfterDestroy::None;
};
