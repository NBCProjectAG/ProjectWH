#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_Floor.generated.h"

/**
 * 층 진행 중 (BONFIRE_FLOW.md §2). 진입 시 층 번호/모드를 정한다 (AWHGameState::AdvanceFloor).
 * - 섬멸 완료(NotifyStageCleared) / 보스 처치(NotifyBossDefeated) → payload.bFloorCleared (토스트, 레벨이 화톳불 방을 연다)
 * - 생존자가 화톳불 방에 들어오면(NotifyBonfireRoomEntered) = 층 클리어 → Bonfire
 * - 전멸 → RunResult
 */
UCLASS()
class PROJECTWH_API UWHRunState_Floor : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Floor; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

	virtual void OnBossDefeated(AActor* Boss) override;
	virtual void OnStageCleared() override;
	virtual void OnBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire) override;
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) override;

private:
	void MarkCleared();

	bool bFloorCleared = false;
};
