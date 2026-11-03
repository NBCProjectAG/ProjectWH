#include "WHItemPickupInteractableComponent.h"
#include "WH/Item/Actors/WHItemPickup.h"

UWHItemPickupInteractableComponent::UWHItemPickupInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHItemPickup", "Pickup", "줍기");
}

bool UWHItemPickupInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHItemPickup* Pickup = Cast<AWHItemPickup>(GetOwner());
	return Pickup && Pickup->CanPickup(Instigator);
}

void UWHItemPickupInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHItemPickup* Pickup = Cast<AWHItemPickup>(GetOwner()))
	{
		Pickup->TryPickup(Instigator);
	}
}
