#include "VTGameState.h"

#include "AI/VTBotController.h"
#include "EngineUtils.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "VTPlayerController.h"
#include "VendingTower.h"

void AVTGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AVTGameState, CurrentPhase);
	DOREPLIFETIME(AVTGameState, PhaseEndTime);
	DOREPLIFETIME(AVTGameState, WinnerPlayerState);
	DOREPLIFETIME(AVTGameState, bWonByCollapse);
	DOREPLIFETIME(AVTGameState, FinalTowers);
	DOREPLIFETIME(AVTGameState, RoundsToWin);
	DOREPLIFETIME(AVTGameState, RoundNumber);
	DOREPLIFETIME(AVTGameState, bSeriesOver);
	DOREPLIFETIME(AVTGameState, SeriesWinner);
	DOREPLIFETIME(AVTGameState, RoomName);
	DOREPLIFETIME(AVTGameState, bQuickMatch);
	DOREPLIFETIME(AVTGameState, MaxMatchPlayers);
	DOREPLIFETIME(AVTGameState, BotCount);
	DOREPLIFETIME(AVTGameState, BotLevel);
	DOREPLIFETIME(AVTGameState, ExploreTime);
	DOREPLIFETIME(AVTGameState, StackTime);
	DOREPLIFETIME(AVTGameState, FightTime);
	DOREPLIFETIME(AVTGameState, ResultTime);
}

float AVTGameState::GetRemainingTime() const
{
	return FMath::Max(0.f, PhaseEndTime - GetServerWorldTimeSeconds());
}

void AVTGameState::SetPhase(EVTMatchPhase NewPhase, float Duration)
{
	if (!HasAuthority())
	{
		return;
	}

	PhaseEndTime = GetServerWorldTimeSeconds() + Duration;
	CurrentPhase = NewPhase;
	ForceNetUpdate();

	// C++ RepNotify 는 서버에서 자동으로 불리지 않는다. 호스트도 클라이언트와 똑같이 처리되도록 직접 부른다
	OnRep_CurrentPhase();
}

void AVTGameState::SetRoomInfo(const FString& InRoomName, bool bInQuickMatch, int32 InMaxPlayers,
	float InExploreTime, float InStackTime, float InFightTime, float InResultTime)
{
	if (!HasAuthority())
	{
		return;
	}

	RoomName = InRoomName;
	bQuickMatch = bInQuickMatch;
	MaxMatchPlayers = FMath::Max(1, InMaxPlayers);
	ExploreTime = InExploreTime;
	StackTime = InStackTime;
	FightTime = InFightTime;
	ResultTime = InResultTime;
	ForceNetUpdate();
	OnRep_RoomInfo();
}

float AVTGameState::StepRoomTime(int32 Which, float Seconds, int32 Direction)
{
	const bool bFight = Which == 2;
	const float Step = bFight ? 30.f : 5.f;
	const float Min = bFight ? 30.f : 5.f;
	const float Max = bFight ? 600.f : 60.f;
	// 칸에 맞지 않는 값(예: 빠른 한 판의 8초)은 다음 칸으로 맞춰진다
	const float Next = Direction > 0 ? (FMath::FloorToFloat(Seconds / Step) + 1.f) * Step : (FMath::CeilToFloat(Seconds / Step) - 1.f) * Step;
	return FMath::Clamp(Next, Min, Max);
}

void AVTGameState::OnRep_CurrentPhase()
{
	UE_LOG(LogVendingTower, Log, TEXT("[Phase] %s → %s (%.1f초)"),
		HasAuthority() ? TEXT("서버") : TEXT("클라"),
		*UEnum::GetValueAsString(CurrentPhase), GetRemainingTime());

	// 이 기기의 로컬 플레이어 컨트롤러에게 알린다 (UI, 입력 전환)
	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			AVTPlayerController* PC = Cast<AVTPlayerController>(It->Get());
			if (PC && HasAuthority() && !PC->IsLocalController())
			{
				PC->SetGameplayPhase(CurrentPhase);
			}
			if (PC && PC->IsLocalController())
			{
				PC->HandlePhaseChanged(CurrentPhase);
			}
		}
	}

	if (HasAuthority() && GetWorld())
	{
		for (TActorIterator<AVTBotController> It(GetWorld()); It; ++It)
		{
			It->HandlePhaseChanged(CurrentPhase);
		}
	}

	OnPhaseChanged.Broadcast(CurrentPhase);
}

void AVTGameState::OnRep_RoomInfo()
{
	OnRoomInfoChanged.Broadcast();
}
