


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayAbilitySpec.h"
#include "WHBTTask_MeleeAttack.generated.h"

class UAbilitySystemComponent;

UCLASS()
class PROJECTWH_API UWHBTTask_MeleeAttack : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_MeleeAttack();

protected:
	// 공격 능력 실행
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

	// 공격 종료 여부 확인
	virtual void TickTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		float DeltaSeconds) override;

	// BT 작업 중단 시 공격 취소
	virtual EBTNodeResult::Type AbortTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

private:
	// 실행 중인 몬스터의 GAS
	TWeakObjectPtr<UAbilitySystemComponent> CachedASC;

	// 이 작업에서 실행한 능력
	FGameplayAbilitySpecHandle ActiveAbilityHandle;
};
