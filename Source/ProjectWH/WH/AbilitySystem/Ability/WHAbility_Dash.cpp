#include "WHAbility_Dash.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "WH/Characters/WHCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

UWHAbility_Dash::UWHAbility_Dash()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// Mutual exclusion with BasicAttack/Dodge: can't dash while attacking, dodging, or already mid-dash
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dash"), false));
	SetAssetTags(Tags);
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
}

void UWHAbility_Dash::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (Character)
	{
		// Determine dash direction from movement velocity, or fallback to actor forward
		FVector DashDirection = Character->GetVelocity().GetSafeNormal2D();
		if (DashDirection.IsNearlyZero())
		{
			DashDirection = Character->GetActorForwardVector();
		}

		// Apply instant directional launch burst
		Character->LaunchCharacter(DashDirection * DashStrength, true, false);
		UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_Dash] Dash executed in direction: %s"), *DashDirection.ToString());
	}

	if (DashMontage)
	{
		UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("DashMontageTask"),
			DashMontage
		);
		MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Dash::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
		MontageTask->ReadyForActivation();
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}
