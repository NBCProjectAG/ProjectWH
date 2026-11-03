#include "WHRelicOrbInteractableComponent.h"
#include "WH/Item/Actors/WHRelicOrb.h"

UWHRelicOrbInteractableComponent::UWHRelicOrbInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHRelicOrb", "Pickup", "유물 줍기");
}

bool UWHRelicOrbInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHRelicOrb* Orb = Cast<AWHRelicOrb>(GetOwner());
	return Orb && Orb->CanAbsorb(Instigator);
}

void UWHRelicOrbInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHRelicOrb* Orb = Cast<AWHRelicOrb>(GetOwner()))
	{
		Orb->TryAbsorb(Instigator);
	}
}
