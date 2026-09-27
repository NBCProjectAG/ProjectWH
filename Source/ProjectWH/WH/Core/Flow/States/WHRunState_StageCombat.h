#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_StageCombat.generated.h"

/**
 * Stage2 섬멸전. 스폰/웨이브 쪽이 잡몹 전원 처치 시 NotifyStageCleared -> RunResult(클리어),
 * 전멸하면 RunResult(전멸).
 */
UCLASS()
class PROJECTWH_API UWHRunState_StageCombat : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::StageCombat; }
	virtual void OnStageCleared() override;
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) override;
};
