#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_RunResult.generated.h"

/**
 * 런 종료 (클리어 / 전멸). 진입 시점에 생존자가 있으면 Cleared, 없으면 Wiped로 판정해 payload.Outcome에 싣는다.
 * 종료 상태 — 다음 전이 없음. 결과창 확인 후 Hub 복귀는 각 클라이언트가 로컬에서
 * UWHSessionSubsystem::ReturnToHub()로 한다 (GAME_FLOW.md §4 "MetaProgression -> Hub").
 */
UCLASS()
class PROJECTWH_API UWHRunState_RunResult : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::RunResult; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

private:
	EWHRunOutcomeType Outcome = EWHRunOutcomeType::None;
};
