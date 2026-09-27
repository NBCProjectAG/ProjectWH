#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_Cutscene.generated.h"

/**
 * Stage1 -> Stage2 사이 컷신. 재생은 연출 쪽이 이 페이즈 진입 GMR을 받아 하고,
 * 끝나면 서버에서 NotifyCutsceneFinished를 부른다 -> StageCombat.
 */
UCLASS()
class PROJECTWH_API UWHRunState_Cutscene : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Cutscene; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void OnUpdateState(float DeltaTime) override;
	virtual void OnCutsceneFinished() override;

protected:
	/** 완료 통지가 끝내 안 와도(컷신 미제작 / 재생 실패) 런이 멈추지 않도록 이 시간 뒤 자동 진행 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase")
	float MaxDurationSeconds = 60.0f;

private:
	float FallbackEndTimeSeconds = -1.0f;
};
