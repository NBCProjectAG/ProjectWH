#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UGameplayEffect;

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

	/** Gameplay Effect applying magic damage to hit target */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Gameplay Effect applying stagger/groggy upon successful parry */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	TSubclassOf<UGameplayEffect> StaggerEffectClass;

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

	/** Multicast RPC to broadcast impact VFX/SFX to all clients */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnImpact(const FHitResult& HitResult);

	/** Blueprint hook for spawning impact VFX / SFX */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Projectile")
	void OnProjectileImpact(const FHitResult& HitResult);
};
