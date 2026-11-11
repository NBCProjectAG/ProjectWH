#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "WHHealingWellEffect.generated.h"

/** Applies the amount supplied by the healing well as an instant Health change. */
UCLASS()
class PROJECTWH_API UWHHealingWellExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class PROJECTWH_API UWHHealingWellEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWHHealingWellEffect();
};
