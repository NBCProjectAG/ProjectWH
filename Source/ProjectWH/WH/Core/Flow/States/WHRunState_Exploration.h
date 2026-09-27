#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_Exploration.generated.h"

/**
 * Stage1 탐색. 층 클리어(NotifyStageCleared) 전에는 포탈 진입을 무시하고,
 * 클리어 후 살아있는 파티원 전원이 포탈에 들어가면 BossFight로 넘어간다.
 * 포탈 액터 스폰/표시는 레벨 쪽 담당 (NotifyStageCleared를 부른 쪽이 포탈을 연다).
 * payload.ReadyPlayers = 포탈에 들어간 플레이어 (진행률 UI "2/3"용)
 */
UCLASS()
class PROJECTWH_API UWHRunState_Exploration : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Exploration; }
	virtual void OnUpdateState(float DeltaTime) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

	virtual void OnStageCleared() override;
	virtual void OnPortalEntered(APlayerState* Player) override;
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) override;

private:
	bool bStageCleared = false;
	TSet<TWeakObjectPtr<APlayerState>> EnteredPlayers;
};
