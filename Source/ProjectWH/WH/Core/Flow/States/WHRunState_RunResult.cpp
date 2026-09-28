#include "WHRunState_RunResult.h"

void UWHRunState_RunResult::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	Outcome = GetAlivePlayers().Num() > 0 ? EWHRunOutcomeType::Cleared : EWHRunOutcomeType::Wiped;
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_RunResult] Run ended: %s"), *UEnum::GetValueAsString(Outcome));
}

void UWHRunState_RunResult::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.Outcome = Outcome;
}
