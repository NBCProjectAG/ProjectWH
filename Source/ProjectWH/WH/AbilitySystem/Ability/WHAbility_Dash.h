#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "WHAbility_Dash.generated.h"

class UAnimMontage;

/**
 * UWHAbility_Dash
 * Instant directional burst dash (Shift key):
 * Launches character in the current movement direction.
 */
UCLASS()
class PROJECTWH_API UWHAbility_Dash : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_Dash();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

protected:
	/** Impulse magnitude applied during dash */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash")
	float DashStrength = 1800.0f;

	/** Dash animation montage */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash")
	TObjectPtr<UAnimMontage> DashMontage;

	UFUNCTION()
	virtual void OnMontageCompleted();

	UFUNCTION()
	virtual void OnMontageInterrupted();
};
