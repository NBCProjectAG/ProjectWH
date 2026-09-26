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

protected:
	virtual void BeginPlay() override;

	bool IsFriendlyTarget(const AActor* TargetActor) const;

	void TickDamage();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<USphereComponent> CollisionComponent;

	// No Niagara System assigned here — each subclass BP picks its own asset in Class Defaults.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** How often (seconds) the field damages everyone currently inside it. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	float TickInterval = 1.0f;

	/** How long the field stays active before disappearing. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	float FieldDuration = 5.0f;

	TSubclassOf<UGameplayEffect> DamageEffectClass;
	FGameplayTagContainer SourceAbilityTags;

private:
	FTimerHandle TickTimerHandle;
};
