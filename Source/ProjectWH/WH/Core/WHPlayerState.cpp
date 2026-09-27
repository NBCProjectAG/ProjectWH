#include "WHPlayerState.h"
#include "Net/UnrealNetwork.h"

AWHPlayerState::AWHPlayerState()
{
}

void AWHPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHPlayerState, PickedAugmentHistory, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, bAutoLootEnabled, COND_OwnerOnly);
}

void AWHPlayerState::Server_SetAutoLootEnabled_Implementation(bool bEnabled)
{
	bAutoLootEnabled = bEnabled;
}

void AWHPlayerState::AddPickedAugment(FName NodeID)
{
	if (HasAuthority())
	{
		PickedAugmentHistory.Add(NodeID);
	}
}
