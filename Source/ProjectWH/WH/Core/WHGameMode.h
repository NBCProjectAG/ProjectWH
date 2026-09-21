#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "WHGameMode.generated.h"

class UWHRunStateBase;

UCLASS()
class PROJECTWH_API AWHGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHGameMode();

	UFUNCTION(BlueprintCallable, Category = "RunPhase")
	void ChangeRunPhase(TSubclassOf<UWHRunStateBase> NewPhaseStateClass);
};
