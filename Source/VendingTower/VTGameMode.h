#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "VTTypes.h"
#include "VTGameMode.generated.h"

class AVTGameState;
class AVTPlayerState;

/**
 * 단계 진행과 승패 판정. 서버에만 있다.
 * 탐색(고스트) → 쌓기(크레인) → 싸움(캐릭터) → 결과 → 메인 메뉴
 *
 * 블루프린트 자식: BP_VT_GameMode. 시간·폰 클래스는 거기 Class Defaults 에서 바꾼다.
 * 테스트용으로 맵 URL 옵션으로 시간을 줄일 수 있다: ?Explore=3?Stack=3?Fight=10?Result=3
 */
UCLASS()
class VENDINGTOWER_API AVTGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AVTGameMode();

	// ---- 튜닝 값 (00-공통-규칙 6장) ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float ExploreDuration = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float StackDuration = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float FightDuration = 180.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	float ResultDuration = 8.f;

	/** 이 인원이 모이면 시작한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Timing")
	int32 PlayersToStart = 2;

	// ---- 단계별 폰 (팀원 B) ----
	/** 탐색 단계 폰. 비어 있으면 충돌 없이 나는 SpectatorPawn 을 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> GhostPawnClass;

	/** 쌓기 단계 폰. 비어 있으면 탑 위에 SpectatorPawn 을 띄운다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> CranePawnClass;

	/** 싸움 단계 캐릭터 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<APawn> CharacterClass;

	/** 탑 액터 (BP_VT_Tower). 비어 있으면 탑 위치만 기록한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	TSubclassOf<AActor> TowerClass;

	/** 크레인 폰을 탑 위치에서 얼마나 위에 띄울지(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	float CraneHeightAboveTower = 600.f;

	/** 싸움 시작 때 캐릭터를 자기 탑에서 얼마나 옆에 세울지(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VT|Classes")
	float CharacterOffsetFromTower = 300.f;

	// ---- 블루프린트에서 쓸 수 있는 함수 ----
	UFUNCTION(BlueprintPure, Category = "VT")
	EVTMatchPhase GetCurrentPhase() const;

	/** 지금 단계를 바로 끝내고 다음 단계로 (테스트용, 서버) */
	UFUNCTION(BlueprintCallable, Exec, Category = "VT")
	void SkipPhase();

	// AGameModeBase
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

protected:
	void SetPhase(EVTMatchPhase Phase, float Duration, void (AVTGameMode::*Next)());

	void StartExplore();
	void StartStack();
	void StartFight();
	void StartResult();
	void FinishMatch();

	/** 승자를 정하고 결과 단계로. ForcedWinner 가 있으면 그 사람이 이긴다 (상대가 나간 경우) */
	void EnterResult(APlayerState* ForcedWinner);

	AVTGameState* GetVTGameState() const;
	TArray<APlayerController*> GetMatchPlayers() const;

	/** 기존 폰을 지우고 Class 를 Location 에 만들어 빙의시킨다 */
	APawn* SwapPawn(APlayerController* PC, TSubclassOf<APawn> Class, const FVector& Location, const FRotator& Rotation);

	/** 고스트 폰이 고른 탑 위치. 인터페이스가 없으면 폰 아래 바닥 */
	FVector QueryTowerAnchor(APawn* Ghost) const;
	FVector ProjectToGround(const FVector& Location, const AActor* Ignore) const;

	FTimerHandle PhaseTimer;
	void (AVTGameMode::*PendingNext)() = nullptr;
	bool bMatchStarted = false;
};
