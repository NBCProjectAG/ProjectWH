#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHPersistentField.generated.h"

class USphereComponent;
class UNiagaraComponent;
class UGameplayEffect;

/**
 * AWHPersistentField
 * Stationary AoE zone spawned by AWHProjectile on impact (e.g. Skill2's persistent-tree fire field).
 * Repeatedly damages non-friendly targets standing inside it until it expires.
 */
UCLASS()
class PROJECTWH_API AWHPersistentField : public AActor
{
	GENERATED_BODY()

public:
	AWHPersistentField();

	void SetDamageEffectClass(TSubclassOf<UGameplayEffect> InDamageEffectClass) { DamageEffectClass = InDamageEffectClass; }
	void SetSourceAbilityTags(const FGameplayTagContainer& InTags) { SourceAbilityTags = InTags; }

	/** Must be called before BeginPlay (spawn deferred) */
	void SetActivationDelay(float InDelay) { ActivationDelay = FMath::Max(0.0f, InDelay); }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	bool IsFriendlyTarget(const AActor* TargetActor) const;

	void TickDamage();

	/** Server: called for each hostile target inside the field on every damage tick, after its damage. */
	virtual void OnServerTickTarget(AActor* Target) {}

	/** Every machine: the field stopped damaging (its VFX is about to fade out). */
	virtual void OnFieldEnded() {}

	/** Windup over: swaps the windup VFX for the main VFX and starts damaging */
	void ActivateField();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<USphereComponent> CollisionComponent;

	// No Niagara System assigned here — each subclass BP picks its own asset in Class Defaults.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** Shown only during ActivationDelay (e.g. a magic circle being drawn). Asset picked per subclass BP, same as VFXComponent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<UNiagaraComponent> WindupVFXComponent;

	/**
	 * Seconds between spawning and the field going live (main VFX + damage). 0 = live on spawn, first
	 * damage after TickInterval. Above 0, the first damage lands the moment the windup ends.
	 */
	UPROPERTY(EditDefaultsOnly, Replicated, Category = "WH|Field", meta = (ClampMin = "0.0"))
	float ActivationDelay = 0.0f;

	/** How often (seconds) the field damages everyone currently inside it. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	float TickInterval = 1.0f;

	/** How long the field stays active (after ActivationDelay) before disappearing. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	float FieldDuration = 5.0f;

	TSubclassOf<UGameplayEffect> DamageEffectClass;
	FGameplayTagContainer SourceAbilityTags;

private:
	FTimerHandle TickTimerHandle;
	FTimerHandle ActivationTimerHandle;
};
