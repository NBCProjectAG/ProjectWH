


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_Guard.generated.h"

class AWHMonsterCharacterBase;

UCLASS()
class PROJECTWH_API UWHBTTask_Guard : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_Guard();

protected:
	// 방어 시작과 정면 방어 성공 시마다 다시 확보할 유지 시간
	UPROPERTY(EditAnywhere, Category = "Guard",
		meta = (ClampMin = "0.1"))
	float GuardDuration = 1.5f;
	
	// 방어 시간의 무작위 편차
	UPROPERTY(EditAnywhere, Category = "Guard",
		meta = (ClampMin = "0.0"))
	float GuardTimeDeviation = 0.5f;

	// 대상이 멀어지면 방어를 풀고 재접근
	UPROPERTY(EditAnywhere, Category = "Guard",
		meta = (ClampMin = "0.0", Units = "cm"))
	float GuardBreakDistance = 350.f;

	// 방어 시작
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

	// 유지 시간과 대상 상태 확인
	virtual void TickTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		float DeltaSeconds) override;

	// 다른 행동으로 전환되면 방어 해제
	virtual EBTNodeResult::Type AbortTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

	// 정상 종료와 중단 모두 정리
	virtual void OnTaskFinished(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		EBTNodeResult::Type TaskResult) override;

private:
	TWeakObjectPtr<AWHMonsterCharacterBase> GuardMonster;
	TWeakObjectPtr<AActor> GuardTarget;

	// 이번 방어에서 사용할 시간. 피격 때 재추첨하지 않고 같은 길이로 갱신
	float GuardHoldDuration = 0.f;

	// 이 태스크가 시작한 방어 정리
	void CleanupGuard();
};