#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_BossFight.generated.h"

/**
 * 보스전. 보스 사망 처리 쪽이 NotifyBossDefeated를 부르면 AugmentSelect로, 전멸하면 RunResult로.
 * 보스 HP바는 보스 액터가 자체 복제하므로 payload에 담지 않는다 (GAME_FLOW_ARCHITECTURE.md §4.3).
 */
UCLASS()
class PROJECTWH_API UWHRunState_BossFight : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::BossFight; }
	virtual void OnBossDefeated(AActor* Boss) override;
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) override;
};
