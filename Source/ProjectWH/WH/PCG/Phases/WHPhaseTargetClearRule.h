#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/WHRoomClearRule.h"
#include "WHPhaseTargetClearRule.generated.h"

// 체력 기준 대상의 패배로 이 방만 클리어한다. 보스 처치 런 알림은 보내지 않는다.
UCLASS(DisplayName = "Phase Target Defeated")
class PROJECTWH_API UWHPhaseTargetClearRule : public UWHRoomClearRule
{
    GENERATED_BODY()

public:
    virtual void BeginRule_Implementation() override;
    virtual void EndRule_Implementation() override;

private:
    void CheckTarget();
    TWeakObjectPtr<AActor> ObservedTarget;
    FTimerHandle CheckTimerHandle;
    bool bObservedTarget = false;
};
