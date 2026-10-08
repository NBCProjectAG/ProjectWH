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

UCLASS()
class PROJECTWH_API UWHRelicAuraDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHRelicAuraDamageEffect();
};
