#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHGameplayAbility.generated.h"

class AWHCharacter;
class AWHPlayerController;
class UWHAbilitySystemComponent;
class AWHProjectile;
class UGameplayEffect;

UCLASS()
class PROJECTWH_API UWHGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWHGameplayAbility();

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	AWHCharacter* GetWHCharacterFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	AWHPlayerController* GetWHPlayerControllerFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	UWHAbilitySystemComponent* GetWHAbilitySystemComponentFromActorInfo() const;

protected:
	/**
	 * Rotates the avatar to face the camera aim direction, raycasts from the camera to screen center,
	 * and computes a spawn transform for a thrown projectile in front of the (newly-faced) avatar.
	 * Returns false if there is no valid avatar/world (caller should abort the throw in that case).
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Ability")
	bool ComputeProjectileSpawnTransform(
		FVector& OutSpawnLocation,
		FRotator& OutSpawnRotation,
		float ForwardOffset = 80.0f,
		float UpOffset = 40.0f,
		float TraceDistance = 10000.0f) const;

	/** Shared AbilityTask_PlayMontageAndWait completion handler: ends the ability normally. */
	UFUNCTION()
	virtual void OnMontageCompleted();

	/** Shared AbilityTask_PlayMontageAndWait interrupt/cancel handler: ends the ability as cancelled. */
	UFUNCTION()
	virtual void OnMontageInterrupted();

	/** Cooldown before SkillCooldownReductionPercent (Shared 증강) is applied. 0 = no cooldown. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cooldown")
	float BaseCooldownSeconds = 0.f;

	// CooldownGameplayEffectClass still grants its own cooldown tag as usual (required by the engine's
	// cooldown validation); this override only replaces the GE's static duration with one computed
	// from BaseCooldownSeconds scaled by SkillCooldownReductionPercent.
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

	/**
	 * Spawns ProjectileClassToSpawn in a fan spread (fixed 30-degree total width, evenly divided)
	 * based on the caster's ProjectileCount attribute (2/4/8 from the shared augment tree). Shared by
	 * BasicAttack and skill abilities so a ProjectileCount buff affects every projectile-throwing
	 * ability consistently, not just the one that first implemented it.
	 */
	void SpawnFannedProjectiles(
		TSubclassOf<AWHProjectile> ProjectileClassToSpawn,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		TSubclassOf<UGameplayEffect> StaggerEffectClass,
		const FGameplayTagContainer& InSourceAbilityTags);
};
