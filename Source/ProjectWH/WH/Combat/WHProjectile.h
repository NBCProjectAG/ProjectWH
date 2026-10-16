#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UGameplayEffect;
class UNiagaraComponent;
class UNiagaraSystem;
class AWHPersistentField;

/**
 * AWHProjectile
 * Base projectile actor for ranged magic attacks (e.g. Energy Bolt):
 * - Replicated actor with ProjectileMovementComponent
 * - Evaluates parry counter on hit (State.Monster.Telegraph.Parryable)
 * - Applies damage Gameplay Effect (Combat.Damage.Magic)
 */
UCLASS()
class PROJECTWH_API AWHProjectile : public AActor
{
	GENERATED_BODY()

public:
	AWHProjectile();

	USphereComponent* GetCollisionComponent() const { return CollisionComponent; }
	UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovementComponent; }

	void SetDamageEffectClass(TSubclassOf<UGameplayEffect> InClass) { DamageEffectClass = InClass; }
	void SetStaggerEffectClass(TSubclassOf<UGameplayEffect> InClass) { StaggerEffectClass = InClass; }

	/**
	 * Tags identifying the ability that spawned this projectile (e.g. Ability.Skill1). Stamped onto
	 * the damage GE spec's Source Tags on hit so a shared damage GE's Execution Calculation
	 * (WHBasicDamageExecution) can tell which skill dealt the hit and apply the right coefficient.
	 * The projectile is spawned directly via the ASC (not UGameplayAbility::MakeOutgoingGameplayEffectSpec),
	 * so AbilityTags wouldn't otherwise reach the spec's Source Tags at all.
	 */
	void SetSourceAbilityTags(const FGameplayTagContainer& InTags) { SourceAbilityTags = InTags; }

	/** Returns true if the target is an ally (shares identical TeamTag with instigator) */
	UFUNCTION(BlueprintCallable, Category = "WH|Combat")
	bool IsFriendlyTarget(const AActor* TargetActor) const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<USphereComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovementComponent;

	/**
	 * Every projectile variant's looping travel VFX (e.g. a fireball's flame trail). Exists on the
	 * base class so every subclass gets this slot automatically instead of each BP having to add
	 * its own visual component by hand. Assign the Niagara System per-BP in Class Defaults.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** 피격 지점에 한 번 띄우는 VFX. +X가 투사체 진행 방향을 향하도록 회전해서 스폰한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UNiagaraSystem> ImpactVFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0.01"))
	float ImpactVFXScale = 1.0f;

	/** 터질 때 화면 흔들림 단계 (1~5, 프로젝트 설정 WH Combat). 0 = 안 흔듦 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0", ClampMax = "5"))
	int32 ImpactShakeLevel = 0;

	/**
	 * Gameplay Effect applying magic damage to hit target. Not EditDefaultsOnly on purpose: every
	 * spawner (WHAbility_ProjectileSkill, WHAbility_BasicAttack) always calls SetDamageEffectClass
	 * right after spawning, so a per-BP default here would be dead data that only invites mistakes
	 * (e.g. wiring an augment tree's self-buff GE here instead of the actual on-hit damage GE).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Gameplay Effect applying stagger/groggy upon successful parry */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	TSubclassOf<UGameplayEffect> StaggerEffectClass;

	/**
	 * If set, impact spawns this persistent AoE field (which handles its own repeated damage) instead
	 * of applying DamageEffectClass directly to the hit target. Used by persistent-tree skills (e.g.
	 * Skill2's fire field) whose projectile is just delivery — the field is what actually deals damage.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<AWHPersistentField> FieldClassToSpawnOnImpact;

	/** Tag identifying an enemy attack that is parryable */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	FGameplayTag ParryTelegraphTag;

	UPROPERTY()
	bool bHasImpacted = false;

	UPROPERTY()
	FGameplayTagContainer SourceAbilityTags;

	UFUNCTION()
	virtual void OnHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	/** Server: a hostile target was just hit (after damage/field spawn). Subclasses add on-hit effects here. */
	virtual void OnServerHitTarget(AActor* Target, const FHitResult& Hit) {}

	/** Server: the projectile is about to burst at Hit, whatever it hit (enemy, wall, floor). DirectTarget = the enemy it hit, or null. */
	virtual void OnServerImpact(const FHitResult& Hit, AActor* DirectTarget) {}

	/** Spawns FieldClassToSpawnOnImpact at the impact point, handing it the same damage GE/source tags. */
	void SpawnPersistentField(const FHitResult& Hit);

	/** Multicast RPC to broadcast impact VFX/SFX to all clients */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnImpact(const FHitResult& HitResult);

	/** Blueprint hook for spawning impact VFX / SFX */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Projectile")
	void OnProjectileImpact(const FHitResult& HitResult);
};
