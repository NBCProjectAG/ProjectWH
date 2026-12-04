#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "WHRelicRuntimeEffects.generated.h"

// Time-limited consumable marker; healing is driven by confirmed damage events.
UCLASS()
class PROJECTWH_API UWHConsumableLifeStealEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHConsumableLifeStealEffect();
};

/**
 * 주기 회복: 최대 체력 × Data.Item.HealthChange 만큼, 단 체력이 최대 체력 × Data.Item.HealthCapPercent에 닿으면 거기까지만.
 * 상한 SetByCaller가 없으면 최대 체력까지 (300007).
 */
UCLASS()
class PROJECTWH_API UWHMaxHealthPercentRegenExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class PROJECTWH_API UWHRelicAuraDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

UCLASS()
class PROJECTWH_API UWHRelicHealthEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicHealthEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicDashOnlyStatsEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicDashOnlyStatsEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicAttackEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicAttackEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicAttackMultiplierEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicAttackMultiplierEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicDefenseEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicDefenseEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicMaxHealthEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicMaxHealthEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicMoveSpeedEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicMoveSpeedEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicProjectileLimitEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicProjectileLimitEffect();
};

/**
 * 유물 상시 효과(DA WhileOwnedEffects)용: 매초 체력 += Data.Item.HealthChange (음수 = 소모).
 * 에셋 태그 Damage.Type.SelfCost라 피격 반응·피해 숫자·전투 상태·회피 판정에 안 걸린다 (300006)
 */
UCLASS()
class PROJECTWH_API UWHRelicSelfCostEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicSelfCostEffect();
};

/** 유물 상시 효과(DA WhileOwnedEffects)용: 투사체 전용 추가 수 += Data.Item.ProjectileBonusCount */
UCLASS()
class PROJECTWH_API UWHItemProjectileBonusEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHItemProjectileBonusEffect();
};

UCLASS()
class PROJECTWH_API UWHRelicAuraDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicAuraDamageEffect();
};
