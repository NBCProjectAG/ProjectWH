


#include "WHBTTask_FinishReturnHome.h"

#include "BehaviorTree/BehaviorTreeComponent.h"
#include "WH/Monster/AI/WHMonsterAIController.h"

UWHBTTask_FinishReturnHome::UWHBTTask_FinishReturnHome()
{
	NodeName = TEXT("Finish Return Home");
}

EBTNodeResult::Type UWHBTTask_FinishReturnHome::ExecuteTask(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory)
{
	AWHMonsterAIController* Controller =
		Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

	if (!Controller)
	{
		return EBTNodeResult::Failed;
	}

	// 복귀 요청 해제
	Controller->FinishReturnHome();

	return EBTNodeResult::Succeeded;
}
