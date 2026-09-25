#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "WHAbility_ProjectileSkill.generated.h"

class UAnimMontage;
class UGameplayEffect;
class AWHProjectile;

/**
 * UWHAbility_ProjectileSkill
 * Shared base for ranged magic skills that throw a projectile at the camera crosshair target
 * (see UWHGameplayAbility::ComputeProjectileSpawnTransform). Concrete effects (damage amount,
 * status effects, VFX) are left to the projectile/GE assets assigned per Blueprint subclass.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHAbility_ProjectileSkill : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_ProjectileSkill();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

protected:
	/** Projectile class thrown by this skill */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<AWHProjectile> ProjectileClass;

	/** Gameplay Effect applying this skill's damage on hit */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Cast animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TObjectPtr<UAnimMontage> CastMontage;
};
