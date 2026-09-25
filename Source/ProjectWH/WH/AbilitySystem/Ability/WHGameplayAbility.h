#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHGameplayAbility.generated.h"

class AWHCharacter;
class AWHPlayerController;
class UWHAbilitySystemComponent;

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
};
