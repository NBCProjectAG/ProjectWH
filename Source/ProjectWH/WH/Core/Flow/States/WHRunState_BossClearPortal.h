#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_BossClearPortal.generated.h"

/**
 * 증강 선택 후 보스방 정비 시간. 클리어 포탈 스폰은 레벨 쪽이 이 페이즈 진입 GMR
 * (서버에서도 발행됨: Message.Run.PhaseChanged.BossClearPortal)을 받아 처리한다.
 * 살아있는 전원이 포탈에 들어가거나, 첫 진입 후 CountdownSeconds가 지나면 Cutscene으로.
 * payload: PhaseEndTimeSeconds = 카운트다운 마감(첫 진입 전엔 -1), ReadyPlayers = 진입한 플레이어
 */
UCLASS()
class PROJECTWH_API UWHRunState_BossClearPortal : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::BossClearPortal; }
	virtual void OnUpdateState(float DeltaTime) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;
	virtual void OnPortalEntered(APlayerState* Player) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase")
	float CountdownSeconds = 10.0f;

private:
	float EndTimeSeconds = -1.0f;
	TSet<TWeakObjectPtr<APlayerState>> EnteredPlayers;
};
