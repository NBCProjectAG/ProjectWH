#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHAbility_Dodge.generated.h"

class UAnimMontage;
class UGameplayEffect;

/**
 * UWHAbility_Dodge
 * Dodge roll & Perfect Dodge (RMB):
 * - Grants temporary invulnerability during roll (State.Buff.Invulnerable)
 * - Checks for enemy telegraph (State.Monster.Telegraph.Dodgeable) within radius
 * - On Perfect Dodge: applies random stat boost buff GE
 */
UCLASS()
class PROJECTWH_API UWHAbility_Dodge : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_Dodge();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

protected:
	/** Dodge roll animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeMontage;

	/** Montage used when dodging while standing still (e.g. back roll). Falls back to DodgeMontage if unset */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> IdleDodgeMontage;

	/** Horizontal speed (cm/s) below which the character counts as standing still */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float IdleSpeedThreshold = 10.0f;

	/** Time (s) into the moving dodge montage after which held movement input exits into locomotion */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float RunExitStartTime = 0.75f;

	/** Blend-out time (s) used when exiting the dodge into locomotion */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float RunExitBlendTime = 0.25f;

	/** Forward impulse applied during dodge */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float DodgeImpulse = 1200.0f;

	/** Radius to detect incoming dodgeable boss attacks (in cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float DetectionRadius = 500.0f;

	/** Tag applied to character during dodge to confer invulnerability */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	FGameplayTag InvulnerableTag;

	/** Tag identifying an enemy attack that can trigger Perfect Dodge */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	FGameplayTag DodgeableTelegraphTag;

	/** Buff effect applied to player upon successful Perfect Dodge */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TSubclassOf<UGameplayEffect> PerfectDodgeBuffClass;

	/** Checks if any enemy within detection radius has active Dodgeable telegraph */
	virtual bool CheckPerfectDodgeWindow() const;

	/** Triggered when perfect dodge conditions are met */
	virtual void ApplyPerfectDodgeReward();

	/** Locally controlled only: ends the dodge early into locomotion while movement input is held */
	void CheckRunExit();

	FTimerHandle RunExitTimerHandle;
};
