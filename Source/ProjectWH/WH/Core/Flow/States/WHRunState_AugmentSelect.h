#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_AugmentSelect.generated.h"

class UWHAugmentComponent;

/**
 * 보스 처치 후 증강 선택 (GAME_FLOW_ARCHITECTURE.md §4.4).
 * 진입 시 각 플레이어에게 개별로 후보를 제시(Client RPC — 남의 후보는 네트워크로도 안 감)하고,
 * 전원 선택 또는 제한 시간 초과(미선택자는 제시된 후보 중 무작위 강제 적용) 시 BossClearPortal로.
 * payload: PhaseEndTimeSeconds = 마감 시각, ReadyPlayers = 선택 끝낸 플레이어
 */
UCLASS()
class PROJECTWH_API UWHRunState_AugmentSelect : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::AugmentSelect; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void OnUpdateState(float DeltaTime) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase")
	float SelectDurationSeconds = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category = "RunPhase")
	int32 NumChoices = 3;

private:
	float EndTimeSeconds = -1.0f;
	TMap<TWeakObjectPtr<APlayerState>, TWeakObjectPtr<UWHAugmentComponent>> OfferedPlayers;
	TSet<TWeakObjectPtr<APlayerState>> ReadyPlayers;
};
