#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayAbilitySpecHandle.h"
#include "WHBossBTTask_PerformBossAttack.generated.h"

class AWHBossBaseController;
class AWHCharacter;
class UAbilitySystemComponent;
struct FAbilityEndedData;

UCLASS()
class PROJECTWH_API UWHBossBTTask_PerformBossAttack : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBossBTTask_PerformBossAttack();
	
protected:
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

	virtual void TickTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		float DeltaSeconds) override;

	virtual EBTNodeResult::Type AbortTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

private:
	FGameplayAbilitySpecHandle ActiveAbilityHandle;
	TWeakObjectPtr<UAbilitySystemComponent> ActiveASC;
};