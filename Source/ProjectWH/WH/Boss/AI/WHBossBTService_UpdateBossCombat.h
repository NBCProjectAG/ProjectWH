#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "WHBossBTService_UpdateBossCombat.generated.h"

struct FBlackboardKeySelector;

UCLASS()
class PROJECTWH_API UWHBossBTService_UpdateBossCombat : public UBTService
{
	GENERATED_BODY()

public:
	UWHBossBTService_UpdateBossCombat();

protected:
	virtual void TickNode(
		UBehaviorTreeComponent& OwnerComp,
		uint8* NodeMemory,
		float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetActorKey;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector bCanAttackKey;

	UPROPERTY(EditAnywhere, Category = "Boss|Combat",meta = (ClampMin = "0.0"))
	float AttackRange = 300.f;

	UPROPERTY(EditAnywhere, Category = "Boss|Combat")
	bool bDrawAttackRange = true;
};