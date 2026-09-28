


#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "WHBasicDamageExecution.generated.h"

UCLASS()
class PROJECTWH_API UWHBasicDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UWHBasicDamageExecution();

	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
