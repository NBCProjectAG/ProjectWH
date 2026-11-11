#include "WHHealingWellEffect.h"

#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

void UWHHealingWellExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
	FGameplayEffectCustomExecutionOutput& Output) const
{
	const FGameplayTag HealTag = FGameplayTag::RequestGameplayTag(TEXT("Data.HealingWell.Amount"), false);
	const float Amount = HealTag.IsValid()
		? Parameters.GetOwningSpec().GetSetByCallerMagnitude(HealTag, false, 0.f)
		: 0.f;
	if (Amount > 0.f)
	{
		Output.AddOutputModifier(FGameplayModifierEvaluatedData(
			UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, Amount));
	}
}

UWHHealingWellEffect::UWHHealingWellEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayEffectExecutionDefinition Execution;
	Execution.CalculationClass = UWHHealingWellExecution::StaticClass();
	Executions.Add(Execution);
}
