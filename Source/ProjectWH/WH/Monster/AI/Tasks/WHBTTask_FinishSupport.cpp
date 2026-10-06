


#include "WHBTTask_FinishSupport.h"

#include "BehaviorTree/BehaviorTreeComponent.h"
#include "WH/Monster/AI/WHMonsterAIController.h"

UWHBTTask_FinishSupport::UWHBTTask_FinishSupport()
{
	NodeName = TEXT("Finish Support");
}

EBTNodeResult::Type UWHBTTask_FinishSupport::ExecuteTask(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory)
{
	AWHMonsterAIController* Controller =
		Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

	if (!Controller)
	{
		return EBTNodeResult::Failed;
	}

	Controller->FinishSupport();

	return EBTNodeResult::Succeeded;
}
