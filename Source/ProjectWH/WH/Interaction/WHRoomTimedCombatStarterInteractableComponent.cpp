#include "WHRoomTimedCombatStarterInteractableComponent.h"

#include "WHRoomTimedCombatStarter.h"

UWHRoomTimedCombatStarterInteractableComponent::UWHRoomTimedCombatStarterInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHRoomTimedCombat", "Start", "시간제한 시작");
}

bool UWHRoomTimedCombatStarterInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHRoomTimedCombatStarter* Starter = Cast<AWHRoomTimedCombatStarter>(GetOwner());
	return Instigator && Starter && Starter->IsAvailable();
}

void UWHRoomTimedCombatStarterInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHRoomTimedCombatStarter* Starter = Cast<AWHRoomTimedCombatStarter>(GetOwner()))
	{
		Starter->TryUse(Instigator);
	}
}
