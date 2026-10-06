


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_FinishSupport.generated.h"

UCLASS()
class PROJECTWH_API UWHBTTask_FinishSupport : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_FinishSupport();

protected:
	// 지원 종료 후 마지막 동료 위치 조사
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;
};
