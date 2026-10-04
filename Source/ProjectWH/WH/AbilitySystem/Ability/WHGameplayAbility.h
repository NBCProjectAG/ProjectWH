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

	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** 누른 순간의 방향(Yaw)을 서버로 보내는 공용 형식. 발동 이벤트 데이터나 ServerSetReplicatedTargetData에 싣는다 */
	static FGameplayAbilityTargetDataHandle MakeYawTargetData(float Yaw);
	static float GetYawFromTargetData(const FGameplayAbilityTargetDataHandle& Data, float Fallback);

protected:
	/** true면 공중(점프/낙하 중)에선 발동하지 않는다 */
	bool bBlockActivationWhileFalling = false;

	/**
	 * 몽타주가 아직 없을 때 발동~발사 사이 시간. 이 동안 몸이 카메라 쪽으로 돈다 (0이면 몸이 돌기 전에 끝난다).
	 * 몽타주가 있으면 노티파이 시점을 쓰고 이 값은 무시된다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Ability", meta = (ClampMin = "0.0"))
	float NoMontageWindupSeconds = 0.3f;

	/**
	 * Camera viewpoint (screen center) used for aiming. Falls back to the avatar's own location/rotation
	 * when there is no player controller. The avatar's body may still be turning toward it.
	 */
	void GetAimViewPoint(FVector& OutLocation, FRotator& OutRotation) const;

	/**
	 * Raycasts from the camera to screen center and computes a spawn transform for a thrown projectile
	 * in front of the avatar along the aim direction (not the body's facing, which may still be turning).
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
