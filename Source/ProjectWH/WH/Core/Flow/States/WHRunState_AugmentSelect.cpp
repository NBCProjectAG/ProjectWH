#include "WHRunState_AugmentSelect.h"
#include "WHRunState_BossClearPortal.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"

void UWHRunState_AugmentSelect::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	EndTimeSeconds = GetServerTimeSeconds() + SelectDurationSeconds;

	for (APlayerState* PS : InGameState->PlayerArray)
	{
		const AWHCharacter* Character = PS ? Cast<AWHCharacter>(PS->GetPawn()) : nullptr;
		UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr;
		if (!AugmentComponent)
		{
			continue;
		}

		AugmentComponent->ServerOfferAugmentChoices(NumChoices);
		OfferedPlayers.Add(PS, AugmentComponent);

		// 더 고를 수 있는 노드가 없으면 후보가 비어서 바로 완료 처리
		if (!AugmentComponent->HasPendingOffer())
		{
			ReadyPlayers.Add(PS);
		}
	}
}

void UWHRunState_AugmentSelect::OnUpdateState(float DeltaTime)
{
	const bool bTimedOut = GetServerTimeSeconds() >= EndTimeSeconds;
	bool bAllReady = true;
	bool bReadyChanged = false;

	for (const TPair<TWeakObjectPtr<APlayerState>, TWeakObjectPtr<UWHAugmentComponent>>& Offer : OfferedPlayers)
	{
		UWHAugmentComponent* AugmentComponent = Offer.Value.Get();
		if (!Offer.Key.IsValid() || !AugmentComponent || ReadyPlayers.Contains(Offer.Key))
		{
			// 나간 플레이어는 기다리지 않는다
			continue;
		}

		if (AugmentComponent->HasPendingOffer() && bTimedOut)
		{
			AugmentComponent->ForceSelectRandomPendingOffer();
		}

		if (AugmentComponent->HasPendingOffer())
		{
			bAllReady = false;
		}
		else
		{
			ReadyPlayers.Add(Offer.Key);
			bReadyChanged = true;
		}
	}

	if (bAllReady)
	{
		TransitionTo(UWHRunState_BossClearPortal::StaticClass());
		return;
	}

	if (bReadyChanged)
	{
		GetStateManager()->RefreshCurrentPhasePayload();
	}
}

void UWHRunState_AugmentSelect::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.PhaseEndTimeSeconds = EndTimeSeconds;
	FillReadyPlayers(ReadyPlayers, OutPayload);
}
