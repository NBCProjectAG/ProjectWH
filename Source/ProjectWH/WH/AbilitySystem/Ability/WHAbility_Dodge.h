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
 * - Perfect Dodge: damage blocked while dodging (AWHCharacter::OnDamageDodged sends AttackDodgedEventTag, WH Combat settings)
 *   applies PerfectDodgeBuffClass once per dodge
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

	/** Buff effect applied to player upon successful Perfect Dodge */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TSubclassOf<UGameplayEffect> PerfectDodgeBuffClass;

	/** Server: damage was blocked during this dodge */
	UFUNCTION()
	void OnAttackDodged(FGameplayEventData Payload);

	/** Triggered when perfect dodge conditions are met */
	virtual void ApplyPerfectDodgeReward();

	/** Locally controlled only: ends the dodge early into locomotion while movement input is held */
	void CheckRunExit();

	FTimerHandle RunExitTimerHandle;
};
