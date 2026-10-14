#include "WHTrapDamageEffect.h"

#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatStatics.h"

void UWHTrapDamageExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
	FGameplayEffectCustomExecutionOutput& Output) const
{
	if (FWHCombatStatics::IsInvulnerable(Parameters.GetTargetAbilitySystemComponent()))
	{
		return;
	}

	const FGameplayTag DamageTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage"), false);
	const float Damage = DamageTag.IsValid()
		? Parameters.GetOwningSpec().GetSetByCallerMagnitude(DamageTag, false, 0.f)
		: 0.f;
	if (Damage > 0.f)
	{
		Output.AddOutputModifier(FGameplayModifierEvaluatedData(
			UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -Damage));
	}
}

UWHTrapDamageEffect::UWHTrapDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayEffectExecutionDefinition Execution;
	Execution.CalculationClass = UWHTrapDamageExecution::StaticClass();
	Executions.Add(Execution);
}
