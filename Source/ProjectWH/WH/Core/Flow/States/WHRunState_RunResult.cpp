#include "WHRunState_RunResult.h"
#include "WH/Core/WHGameState.h"
#include "WH/Record/WHRunRecordComponent.h"

void UWHRunState_RunResult::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	Outcome = GetAlivePlayers().Num() > 0 ? EWHRunOutcomeType::Cleared : EWHRunOutcomeType::Wiped;
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_RunResult] Run ended: %s"), *UEnum::GetValueAsString(Outcome));

	// 각 클라에 결과 패킷 (통계/획득 아이템/미니맵) → 클라가 로컬 기록에 저장
	InGameState->GetRunRecordComponent()->FinishRun(Outcome);
}

void UWHRunState_RunResult::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.Outcome = Outcome;
}
