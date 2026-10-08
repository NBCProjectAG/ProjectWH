#include "WHRelicRuntimeEffects.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatStatics.h"

UWHConsumableLifeStealEffect::UWHConsumableLifeStealEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	FSetByCallerFloat Duration;
	Duration.DataTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Item.Duration"));
	DurationMagnitude = FGameplayEffectModifierMagnitude(Duration);
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
	StackExpirationPolicy = EGameplayEffectStackingExpirationPolicy::ClearEntireStack;
}

void UWHRelicAuraDamageExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
	FGameplayEffectCustomExecutionOutput& Output) const
{
	if (FWHCombatStatics::IsInvulnerable(Parameters.GetTargetAbilitySystemComponent())) return;
	const float Damage = Parameters.GetOwningSpec().GetSetByCallerMagnitude(
		FGameplayTag::RequestGameplayTag(TEXT("Data.Item.RuntimeMagnitude")), false);
	Output.AddOutputModifier(FGameplayModifierEvaluatedData(UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, FMath::Min(0.f, Damage)));
}

namespace
{
	void Configure(UGameplayEffect& Effect, const FGameplayAttribute& Attribute,
		EGameplayModOp::Type Operation, EGameplayEffectDurationType Duration)
	{
		Effect.DurationPolicy = Duration;
		FGameplayModifierInfo Modifier;
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = Operation;
		FSetByCallerFloat Caller;
		Caller.DataTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Item.RuntimeMagnitude"));
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);
		Effect.Modifiers.Add(Modifier);
	}
}

UWHRelicHealthEffect::UWHRelicHealthEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, EGameplayEffectDurationType::Instant);
}
UWHRelicAttackEffect::UWHRelicAttackEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::Additive, EGameplayEffectDurationType::Infinite);
}
UWHRelicDashOnlyStatsEffect::UWHRelicDashOnlyStatsEffect()
{
	for (const FGameplayAttribute Attribute : {UWHCharacterAttributeSet::GetDefenseAttribute(),
		UWHCharacterAttributeSet::GetMaxHealthAttribute(), UWHCharacterAttributeSet::GetMaxManaAttribute(),
		UWHCharacterAttributeSet::GetAttackSpeedAttribute(), UWHCharacterAttributeSet::GetMoveSpeedAttribute(),
		UWHCharacterAttributeSet::GetCriticalChanceAttribute()})
		Configure(*this, Attribute, EGameplayModOp::Multiplicitive, EGameplayEffectDurationType::Infinite);
	FGameplayModifierInfo Projectile;
	Projectile.Attribute = UWHCharacterAttributeSet::GetProjectileCountAttribute();
	Projectile.ModifierOp = EGameplayModOp::Additive;
	Projectile.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(1.f));
	Modifiers.Add(Projectile);
	FGameplayModifierInfo Cooldown;
	Cooldown.Attribute = UWHCharacterAttributeSet::GetSkillCooldownReductionPercentAttribute();
	Cooldown.ModifierOp = EGameplayModOp::Additive;
	Cooldown.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(0.1f));
	Modifiers.Add(Cooldown);
}
UWHRelicAttackMultiplierEffect::UWHRelicAttackMultiplierEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::Multiplicitive, EGameplayEffectDurationType::Infinite);
}
UWHRelicDefenseEffect::UWHRelicDefenseEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetDefenseAttribute(), EGameplayModOp::Additive, EGameplayEffectDurationType::Infinite);
}
UWHRelicMaxHealthEffect::UWHRelicMaxHealthEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetMaxHealthAttribute(), EGameplayModOp::Additive, EGameplayEffectDurationType::Infinite);
}
UWHRelicMoveSpeedEffect::UWHRelicMoveSpeedEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetMoveSpeedAttribute(), EGameplayModOp::Multiplicitive, EGameplayEffectDurationType::Infinite);
}
UWHRelicProjectileLimitEffect::UWHRelicProjectileLimitEffect()
{
	Configure(*this, UWHCharacterAttributeSet::GetProjectileCountAttribute(), EGameplayModOp::Override, EGameplayEffectDurationType::Infinite);
}
UWHRelicAuraDamageEffect::UWHRelicAuraDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayEffectExecutionDefinition Execution;
	Execution.CalculationClass = UWHRelicAuraDamageExecution::StaticClass();
	Executions.Add(Execution);
	Period = 1.f;
	bExecutePeriodicEffectOnApplication = false;
}
