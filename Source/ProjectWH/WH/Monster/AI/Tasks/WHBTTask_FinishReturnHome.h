


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_FinishReturnHome.generated.h"

UCLASS()
class PROJECTWH_API UWHBTTask_FinishReturnHome : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_FinishReturnHome();

protected:
	// 복귀 상태 정리
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;
};