#include "VTPlayerState.h"

#include "Net/UnrealNetwork.h"

void AVTPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AVTPlayerState, TowerHeight);
	DOREPLIFETIME(AVTPlayerState, Tower);
	DOREPLIFETIME(AVTPlayerState, TowerAnchor);
	DOREPLIFETIME(AVTPlayerState, bStackedNothing);
	DOREPLIFETIME(AVTPlayerState, RoundWins);
	DOREPLIFETIME(AVTPlayerState, bIsReady);
	DOREPLIFETIME(AVTPlayerState, bIsHost);
}

void AVTPlayerState::SetTowerHeight(float NewHeight)
{
	if (!HasAuthority())
	{
		return;
	}
	TowerHeight = FMath::Max(0.f, NewHeight);
	ForceNetUpdate();
	OnRep_TowerHeight();
}

void AVTPlayerState::SetReady(bool bInReady)
{
	if (!HasAuthority())
	{
		return;
	}
	bIsReady = bInReady;
	ForceNetUpdate();
	OnRep_RoomState();
}

void AVTPlayerState::SetHost(bool bInHost)
{
	if (!HasAuthority())
	{
		return;
	}
	bIsHost = bInHost;
	ForceNetUpdate();
	OnRep_RoomState();
}

void AVTPlayerState::ResetTower()
{
	Tower = nullptr;
	bStackedNothing = false;
	TowerAnchor = FVector::ZeroVector;
	SetTowerHeight(0.f);
}

void AVTPlayerState::OnRep_TowerHeight()
{
	OnTowerHeightChanged.Broadcast(TowerHeight);
}

void AVTPlayerState::OnRep_RoomState()
{
	OnRoomPlayerChanged.Broadcast();
}
