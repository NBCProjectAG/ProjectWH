


#include "WHBTTask_FinishInvestigation.h"

#include "BehaviorTree/BehaviorTreeComponent.h"
#include "WH/Monster/AI/WHMonsterAIController.h"

UWHBTTask_FinishInvestigation::UWHBTTask_FinishInvestigation()
{
	// BT 에디터에 표시할 이름
	NodeName = TEXT("Finish Investigation");
}

EBTNodeResult::Type UWHBTTask_FinishInvestigation::ExecuteTask(
	UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory)
{
	AWHMonsterAIController* Controller =
		Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

	if (!Controller)
	{
		return EBTNodeResult::Failed;
	}

	// 소음 기억을 지우고 작업 완료
	Controller->FinishInvestigation();

	return EBTNodeResult::Succeeded;
}
