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
#include "WH/Core/WHPlayerController.h"
#include "WH/Tutorial/WHTutorialGameMode.h"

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

	if (BonfireType == EWHBonfireType::AugmentTest)
	{
		return true;
	}

	// 튜토리얼에서는 일반 Rest 화톳불을 강화 선택 단계에만 사용한다.
	if (const AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		return Tutorial->IsAugmentSelectionStep();
	}
	if (const AWHPlayerController* PC = Cast<AWHPlayerController>(Instigator->GetController()))
	{
		const FWHTutorialProgressStruct& Progress = PC->GetTutorialProgress();
		if (Progress.IsValid())
		{
			return Progress.Objective == EWHTutorialObjectiveType::AugmentSelected && !Progress.bCompleted;
		}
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

	if (BonfireType == EWHBonfireType::AugmentTest)
	{
		ShowTestAugmentOffer(Instigator);
		return;
	}

	if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		Tutorial->BeginAugmentSelection(Instigator);
		return;
	}

	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyBonfireInteracted(Instigator->GetPlayerState());
	}
}

void UWHBonfireComponent::ShowTestAugmentOffer(APawn* Instigator)
{
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr;
	const AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!AugmentComponent || !GameMode || !GameState)
	{
		return;
	}

	// 실제 화톳불 페이즈와 같은 순서: 후보 뽑기 → 보여주기 → 마감되면 무작위 적용
	AugmentComponent->ServerRollAugmentChoices(GameMode->GetAugmentChoiceCount());
	const float SelectSeconds = GameMode->GetAugmentSelectSeconds();
	AugmentComponent->ServerShowPendingOffer(GameState->GetServerWorldTimeSeconds() + SelectSeconds);

	FTimerHandle TimeoutHandle;
	GetWorld()->GetTimerManager().SetTimer(TimeoutHandle, FTimerDelegate::CreateWeakLambda(AugmentComponent, [AugmentComponent]()
	{
		AugmentComponent->ForceSelectRandomPendingOffer();
	}), SelectSeconds, false);
}
