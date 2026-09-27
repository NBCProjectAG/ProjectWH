#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_Staging.generated.h"

/**
 * 데디서버 접속 직후, 파티 전원의 맵 로딩을 기다리는 대기 페이즈.
 * AWHGameMode가 전원 로딩 완료(또는 타임아웃)를 알리면 Exploration으로 넘어간다.
 */
UCLASS()
class PROJECTWH_API UWHRunState_Staging : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Staging; }
	virtual void OnAllPlayersLoaded() override;
};
