#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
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

	/** 쏜 뒤 붙인 후딜 태그(State.AttackRecovery)를 뗀다 */
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

protected:
	/**
	 * Spawns this skill's projectile(s) (fan spread + augment actor override applied). Called
	 * after NoMontageWindupSeconds if there's no CastMontage, otherwise deferred until the Event.Ability.LaunchProjectile
	 * gameplay event fires (see WHAnimNotify_SendGameplayEvent) so a cast animation's windup VFX
	 * (e.g. a magic circle) can play before the projectile actually launches.
	 */
	void SpawnSkillProjectiles();

	UFUNCTION()
	void OnLaunchProjectileEvent(FGameplayEventData Payload);

	UFUNCTION()
	void OnNoMontageWindupFinished();

	/** 쏜 뒤에도 HoldAfterLaunchSeconds가 지날 때까지는 끝나지 않는다 (몽타주가 먼저 끝나도) */
	virtual void OnMontageCompleted() override;

	UFUNCTION()
	void EndAfterHold();

	/**
	 * 쏜 뒤 어빌리티(공격 중 상태)를 이만큼 더 유지한다. 그동안 시전자는 움직이지 못하고 공격 방향(락온 대상)을 따라 돈다.
	 * 쏜 것이 한동안 시전자에 붙어 이어지는 기술용 (예: 성광포 레이저 = 모으기 + 쏘기 시간). 0 = 바로 끝
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill", meta = (ClampMin = "0.0", Units = "s"))
	float HoldAfterLaunchSeconds = 0.0f;

	float LaunchTime = 0.0f;

	/** Projectile class thrown by this skill */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<AWHProjectile> ProjectileClass;

	/** Gameplay Effect applying this skill's damage on hit */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Cast animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TObjectPtr<UAnimMontage> CastMontage;

	/**
	 * Augment TreeTag this skill's visual/behavior is overridden by (e.g. Skill1.Tree.Amplify).
	 * Left empty (default) on abilities that never get an actor override, e.g. basic attack.
	 * Set per-subclass constructor (UWHAbility_Skill1 -> Skill1.Tree.Amplify, etc.).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	FGameplayTag AugmentTreeTag;
};
