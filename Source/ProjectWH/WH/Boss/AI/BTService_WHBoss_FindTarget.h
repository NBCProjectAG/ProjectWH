#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/Services/BTService_BlackboardBase.h"
#include "BTService_WHBoss_FindTarget.generated.h"

class AAIController;
class ATriggerBox;
class AWHBossMonsterBase;
class UBlackboardComponent;

/** 첫 입장자를 타깃으로 유지하고, 명시적인 요청이 있을 때만 랜덤 재추첨한다. */
UCLASS()
class PROJECTWH_API UBTService_WHBoss_FindTarget : public UBTService_BlackboardBase
{
	GENERATED_BODY()

public:
	UBTService_WHBoss_FindTarget();

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

private:
	void UpdateTarget(AAIController& Controller, UBlackboardComponent& Blackboard);

	// 보스/영역 교체 시 이전 블랙보드 타깃을 해제한다.
	TWeakObjectPtr<AWHBossMonsterBase> TrackedBoss;
	TWeakObjectPtr<ATriggerBox> TrackedArea;

	friend class FWHBossFindTargetTest;
};
