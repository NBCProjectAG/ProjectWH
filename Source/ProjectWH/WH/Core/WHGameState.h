#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "WHGameState.generated.h"

class UWHRunStateManagerComponent;

UCLASS()
class PROJECTWH_API AWHGameState : public AGameState
{
	GENERATED_BODY()

public:
	AWHGameState();

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetRunStateManagerComponent() const { return RunStateManagerComponent; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<UWHRunStateManagerComponent> RunStateManagerComponent;
};
