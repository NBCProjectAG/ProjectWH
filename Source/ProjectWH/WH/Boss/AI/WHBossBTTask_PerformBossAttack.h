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
	
};