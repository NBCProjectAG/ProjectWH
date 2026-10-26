#include "WHGoblinCageInteractableComponent.h"

#include "WHGoblinCage.h"

UWHGoblinCageInteractableComponent::UWHGoblinCageInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHGoblinCage", "Open", "문 열기");
}

bool UWHGoblinCageInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHGoblinCage* Cage = Cast<AWHGoblinCage>(GetOwner());
	return Instigator && Cage && !Cage->IsLocked();
}

void UWHGoblinCageInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHGoblinCage* Cage = Cast<AWHGoblinCage>(GetOwner()))
	{
		Cage->ToggleByInteraction(Instigator);
	}
}

void UWHGoblinCageInteractableComponent::RefreshText(bool bDoorOpen)
{
	InteractionText = bDoorOpen ? NSLOCTEXT("WHGoblinCage", "Close", "문 닫기") : NSLOCTEXT("WHGoblinCage", "Open", "문 열기");
}
