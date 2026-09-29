#pragma once

#include "CoreMinimal.h"
#include "WHBossMonsterBase.h"
#include "WHBossSkullKnight.generated.h"

class UBehaviorTree;

UCLASS()
class PROJECTWH_API AWHBossSkullKnight : public AWHBossMonsterBase
{
	GENERATED_BODY()

public:
	AWHBossSkullKnight();

	UBehaviorTree* GetBehaviorTree() const { return BehaviorTree.Get(); }

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;
};
