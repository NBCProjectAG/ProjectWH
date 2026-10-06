#include "WHRoomCompletionInteractableComponent.h"
#include "WHRoomCompletionButton.h"

UWHRoomCompletionInteractableComponent::UWHRoomCompletionInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHRoomCompletion", "Complete", "방 완료");
}

bool UWHRoomCompletionInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHRoomCompletionButton* Button = Cast<AWHRoomCompletionButton>(GetOwner());
	return Instigator && Button && Button->IsAvailable();
}

void UWHRoomCompletionInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHRoomCompletionButton* Button = Cast<AWHRoomCompletionButton>(GetOwner()))
	{
		Button->TryUse(Instigator);
	}
}

void UWHRoomCompletionInteractableComponent::UpdateInteractionText(EWHRoomCompletionResultType Result)
{
	switch (Result)
	{
	case EWHRoomCompletionResultType::GiveUp:
		InteractionText = NSLOCTEXT("WHRoomCompletion", "GiveUp", "방 포기");
		break;
	case EWHRoomCompletionResultType::TimedOut:
		InteractionText = NSLOCTEXT("WHRoomCompletion", "TimeOut", "시간 종료");
		break;
	default:
		InteractionText = NSLOCTEXT("WHRoomCompletion", "Complete", "방 완료");
		break;
	}
}
