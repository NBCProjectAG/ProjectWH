#include "WHRoomSpawnerChoiceInteractableComponent.h"
#include "WHRoomSpawnerChoice.h"

UWHRoomSpawnerChoiceInteractableComponent::UWHRoomSpawnerChoiceInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHRoomChoice", "StartCombat", "전투 시작");
}

bool UWHRoomSpawnerChoiceInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHRoomSpawnerChoice* Choice = Cast<AWHRoomSpawnerChoice>(GetOwner());
	return Instigator && Choice && Choice->IsAvailable();
}

void UWHRoomSpawnerChoiceInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHRoomSpawnerChoice* Choice = Cast<AWHRoomSpawnerChoice>(GetOwner()))
	{
		Choice->TryUse(Instigator);
	}
}
