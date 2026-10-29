#include "WHInteractionViewModel.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Interaction/WHInteractionComponent.h"

void UWHInteractionViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController && UGameplayMessageSubsystem::HasInstance(InController))
	{
		FocusListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
			WHMessageTags::Interaction_FocusChanged, this, &ThisClass::HandleFocusChanged);
	}
}

void UWHInteractionViewModel::Unbind()
{
	FocusListener.Unregister();
	bHasTarget = false;
	UE_MVVM_SET_PROPERTY_VALUE(PromptVisibility, ESlateVisibility::Collapsed);
	Super::Unbind();
}

void UWHInteractionViewModel::HandleFocusChanged(FGameplayTag Channel, const FWHInteractionFocusMessageStruct& Message)
{
	UE_MVVM_SET_PROPERTY_VALUE(PromptText, Message.Text);
	bHasTarget = Message.Target != nullptr;
	RefreshVisibility();
}

void UWHInteractionViewModel::SetSuppressed(bool bInSuppressed)
{
	bSuppressed = bInSuppressed;
	RefreshVisibility();
}

void UWHInteractionViewModel::RefreshVisibility()
{
	UE_MVVM_SET_PROPERTY_VALUE(PromptVisibility, bHasTarget && !bSuppressed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
