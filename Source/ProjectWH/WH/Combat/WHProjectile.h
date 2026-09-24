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

	UFUNCTION()
	virtual void OnHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	/** Blueprint hook for spawning impact VFX / SFX */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Projectile")
	void OnProjectileImpact(const FHitResult& HitResult);
};
