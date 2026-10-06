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
	UE_MVVM_SET_PROPERTY_VALUE(PromptVisibility, ESlateVisibility::Collapsed);
	Super::Unbind();
}

void UWHInteractionViewModel::HandleFocusChanged(FGameplayTag Channel, const FWHInteractionFocusMessageStruct& Message)
{
	UE_MVVM_SET_PROPERTY_VALUE(PromptText, Message.Text);
	UE_MVVM_SET_PROPERTY_VALUE(PromptVisibility, Message.Target ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
