#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "WHTrapDamageEffect.generated.h"

/** Applies Data.Trap.Damage as direct environmental damage, without source attack attributes. */
UCLASS()
class PROJECTWH_API UWHTrapDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

/** Default instant damage GE for room traps. Trap Blueprints may replace it with another GE. */
UCLASS()
class PROJECTWH_API UWHTrapDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWHTrapDamageEffect();
};
