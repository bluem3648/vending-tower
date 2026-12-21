#include "VTPlayerState.h"

#include "Net/UnrealNetwork.h"

void AVTPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AVTPlayerState, TowerHeight);
	DOREPLIFETIME(AVTPlayerState, Tower);
	DOREPLIFETIME(AVTPlayerState, TowerAnchor);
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

void AVTPlayerState::ResetTower()
{
	Tower = nullptr;
	TowerAnchor = FVector::ZeroVector;
	SetTowerHeight(0.f);
}

void AVTPlayerState::OnRep_TowerHeight()
{
	OnTowerHeightChanged.Broadcast(TowerHeight);
}
