#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHAbility_BasicAttack.generated.h"

class UAnimMontage;
class UGameplayEffect;
class AWHProjectile;

/**
 * UWHAbility_BasicAttack
 * Battlemage basic attack ability:
 * - Automatically branches into melee staff strike or ranged energy bolt based on target distance
 * - Triggers parry counter if target is in telegraph window (State.Monster.Telegraph.Parryable)
 */
UCLASS()
class PROJECTWH_API UWHAbility_BasicAttack : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_BasicAttack();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

protected:
	/** Maximum distance to treat as a melee attack (in cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	float MeleeRange = 170.0f;

	/** Radius of the melee sphere sweep (in cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	float MeleeRadius = 60.0f;

	/** Melee attack animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TObjectPtr<UAnimMontage> MeleeMontage;

	/** Ranged magic attack animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TObjectPtr<UAnimMontage> RangedMontage;

	/** Projectile class spawned during ranged attack */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TSubclassOf<AWHProjectile> ProjectileClass;

	/** Gameplay Effect applying base damage (e.g. GE_WHBasicDamage) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Gameplay Effect applying stagger/groggy to boss upon successful parry */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	TSubclassOf<UGameplayEffect> StaggerEffectClass;

	/** Tag identifying an enemy attack that is parryable */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	FGameplayTag ParryTelegraphTag;

	/** Checks if an enemy exists within melee range along the camera aim direction */
	virtual bool CheckMeleeTarget(FHitResult& OutHitResult) const;

	/** Fires the ranged bolt or applies the melee hit (re-checked at this moment). Runs once per activation. */
	void PerformAttack();

	/** Event.Ability.LaunchProjectile / Event.Ability.MeleeHit from the montage's notify */
	UFUNCTION()
	void OnAttackEvent(FGameplayEventData Payload);

	UFUNCTION()
	void OnNoMontageWindupFinished();

	virtual void OnMontageCompleted() override;

	/** Executes melee physical strike and evaluates parry */
	virtual void PerformMeleeAttack(const FHitResult& HitResult);

	/** Executes ranged magic energy bolt attack */
	virtual void PerformRangedAttack();

	/** Applies damage GE to the target with appropriate combat tags */
	virtual void ApplyDamageToTarget(AActor* TargetActor, const FGameplayTag& DamageTypeTag);

private:
	/** Melee or ranged, decided at activation */
	bool bIsMeleeAttack = false;

	bool bAttackPerformed = false;
};
