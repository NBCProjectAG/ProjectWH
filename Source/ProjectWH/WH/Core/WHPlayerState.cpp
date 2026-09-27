#include "WHPlayerState.h"
#include "Net/UnrealNetwork.h"

AWHPlayerState::AWHPlayerState()
{
}

void AWHPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHPlayerState, PickedAugmentHistory, COND_OwnerOnly);
}

void AWHPlayerState::AddPickedAugment(FName NodeID)
{
	if (HasAuthority())
	{
		PickedAugmentHistory.Add(NodeID);
	}
}
