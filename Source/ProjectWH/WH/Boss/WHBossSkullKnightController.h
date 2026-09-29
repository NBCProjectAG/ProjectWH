#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "WHBossSkullKnightController.generated.h"

UCLASS()
class PROJECTWH_API AWHBossSkullKnightController : public AAIController
{
	GENERATED_BODY()

protected:
	virtual void OnPossess(APawn* InPawn) override;
	
/*protected:
	void RefreshTarget();
	virtual void OnUnPossess() override;

	FTimerHandle TargetRefreshTimer;*/
};
