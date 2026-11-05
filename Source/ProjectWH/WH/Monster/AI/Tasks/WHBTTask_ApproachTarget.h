


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_ApproachTarget.generated.h"

UCLASS()
class PROJECTWH_API UWHBTTask_ApproachTarget : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UWHBTTask_ApproachTarget();

protected:
	// 두 캡슐 사이에 남겨 둘 거리. 사거리가 짧은 몬스터는 0으로 두고 공격 가능할 때 멈춘다.
	UPROPERTY(EditAnywhere, Category = "Approach", meta = (ClampMin = "0.0", Units = "cm"))
	float ApproachAcceptanceRadius = 30.f;

	// 타깃 접근 시작
	virtual EBTNodeResult::Type ExecuteTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

	// 공격 가능 여부와 이동 상태 확인
	virtual void TickTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		float DeltaSeconds) override;

	// 다른 행동으로 전환되면 이동 중단
	virtual EBTNodeResult::Type AbortTask(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory) override;

private:
	// 이번에 접근 중인 대상
	TWeakObjectPtr<AActor> ApproachTarget;

	// 다음 경로 요청 시간
	double NextRepathTime = 0.0;

	// 이동 진전이 없는 시간
	float BlockedTime = 0.f;

	// 이동 진전 확인용 위치
	FVector LastProgressLocation = FVector::ZeroVector;

	// 부분 경로를 허용해서 이동 요청
	void RequestApproach(UBehaviorTreeComponent& OwnerComp);
};
