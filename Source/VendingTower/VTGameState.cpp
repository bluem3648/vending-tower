#include "VTGameState.h"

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

	OnPhaseChanged.Broadcast(CurrentPhase);
}
