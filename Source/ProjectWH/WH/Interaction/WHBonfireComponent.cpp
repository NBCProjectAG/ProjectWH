#include "WHBonfireComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"

UWHBonfireComponent::UWHBonfireComponent()
{
	InteractionText = NSLOCTEXT("WHBonfire", "Bonfire", "화톳불");
}

bool UWHBonfireComponent::CanInteract(const APawn* Instigator) const
{
	if (!Instigator)
	{
		return false;
	}

	if (BonfireType == EWHBonfireType::ElementSelect)
	{
		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
		const FGameplayTag SelectedTag = FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false);
		return ASC && SelectedTag.IsValid() && !ASC->HasMatchingGameplayTag(SelectedTag);
	}

	// 휴식 화톳불은 화톳불 방 페이즈에서만 (붕괴 중 제외). 페이즈는 복제되므로 클라/서버 같은 판정.
	const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
	const UWHRunStateManagerComponent* Manager = GS ? GS->GetRunStateManagerComponent() : nullptr;
	if (!Manager)
	{
		return false;
	}
	const FWHRunPhaseStateDataStruct& Data = Manager->GetCurrentPhaseStateData();
	return Data.PhaseType == EWHRunPhaseType::Bonfire && !Data.Payload.bCollapsing;
}

void UWHBonfireComponent::Interact(APawn* Instigator)
{
	if (BonfireType == EWHBonfireType::ElementSelect)
	{
		const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
		if (UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr)
		{
			AugmentComponent->PromptStartingElementSelection();
		}
		return;
	}

	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyBonfireInteracted(Instigator->GetPlayerState());
	}
}
