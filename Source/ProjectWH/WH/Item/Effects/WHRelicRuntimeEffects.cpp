#include "WHRelicRuntimeEffects.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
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

void UWHMaxHealthPercentRegenExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
	FGameplayEffectCustomExecutionOutput& Output) const
{
	const UAbilitySystemComponent* TargetASC = Parameters.GetTargetAbilitySystemComponent();
	if (!TargetASC) return;
	const FGameplayEffectSpec& Spec = Parameters.GetOwningSpec();
	const float Percent = Spec.GetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.HealthChange")), false, 0.f);
	const float CapPercent = Spec.GetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.HealthCapPercent")), false, 1.f);
	const float MaxHealth = TargetASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	const float Health = TargetASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
	const float Heal = FMath::Min(MaxHealth * Percent, MaxHealth * CapPercent - Health);
	if (Heal > 0.f)
	{
		Output.AddOutputModifier(FGameplayModifierEvaluatedData(UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, Heal));
	}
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
	// 투사체 전용 추가 수도 0으로 고정 (고정 전 수는 UWHRelicRuntimeComponent::UpdateOwnedModifiers가 배율로 바꾼다)
	FGameplayModifierInfo Bonus;
	Bonus.Attribute = UWHCharacterAttributeSet::GetProjectileBonusCountAttribute();
	Bonus.ModifierOp = EGameplayModOp::Override;
	Bonus.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(0.f));
	Modifiers.Add(Bonus);
}
UWHRelicSelfCostEffect::UWHRelicSelfCostEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = 1.f;
	FGameplayModifierInfo Health;
	Health.Attribute = UWHCharacterAttributeSet::GetHealthAttribute();
	Health.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Caller;
	Caller.DataTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Item.HealthChange"));
	Health.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);
	Modifiers.Add(Health);

	FInheritedTagContainer AssetTags;
	AssetTags.Added.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Damage.Type.SelfCost")));
	// 생성자에선 FindOrAddComponent(NewObject)를 못 쓴다
	UAssetTagsGameplayEffectComponent* AssetTagsComponent = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("AssetTags"));
	GEComponents.Add(AssetTagsComponent);
	AssetTagsComponent->SetAndApplyAssetTagChanges(AssetTags);
}

UWHItemProjectileBonusEffect::UWHItemProjectileBonusEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo Bonus;
	Bonus.Attribute = UWHCharacterAttributeSet::GetProjectileBonusCountAttribute();
	Bonus.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Caller;
	Caller.DataTag = FGameplayTag::RequestGameplayTag(TEXT("Data.Item.ProjectileBonusCount"));
	Bonus.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);
	Modifiers.Add(Bonus);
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
