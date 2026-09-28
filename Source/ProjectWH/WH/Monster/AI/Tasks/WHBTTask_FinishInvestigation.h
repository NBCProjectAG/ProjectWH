


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_FinishInvestigation.generated.h"

UCLASS()
class PROJECTWH_API UWHBTTask_FinishInvestigation : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_FinishInvestigation();

protected:
	// BT가 이 작업을 실행할 때 호출
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;
};
