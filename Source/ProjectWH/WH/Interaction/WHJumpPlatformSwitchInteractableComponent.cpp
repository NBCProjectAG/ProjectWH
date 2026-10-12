#include "WHJumpPlatformSwitchInteractableComponent.h"

#include "WHJumpPlatformSwitch.h"

UWHJumpPlatformSwitchInteractableComponent::UWHJumpPlatformSwitchInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHJumpPlatform", "Reveal", "발판 소환");
}

bool UWHJumpPlatformSwitchInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHJumpPlatformSwitch* PlatformSwitch = Cast<AWHJumpPlatformSwitch>(GetOwner());
	return Instigator && PlatformSwitch && PlatformSwitch->IsAvailable();
}

void UWHJumpPlatformSwitchInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHJumpPlatformSwitch* PlatformSwitch = Cast<AWHJumpPlatformSwitch>(GetOwner()))
	{
		PlatformSwitch->TryUse(Instigator);
	}
}
