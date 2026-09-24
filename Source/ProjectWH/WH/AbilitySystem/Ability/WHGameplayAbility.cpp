#include "WHGameplayAbility.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"

UWHGameplayAbility::UWHGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

AWHCharacter* UWHGameplayAbility::GetWHCharacterFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
}

AWHPlayerController* UWHGameplayAbility::GetWHPlayerControllerFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHPlayerController>(CurrentActorInfo->PlayerController.Get()) : nullptr;
}

UWHAbilitySystemComponent* UWHGameplayAbility::GetWHAbilitySystemComponentFromActorInfo() const
{
	return CurrentActorInfo ? Cast<UWHAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get()) : nullptr;
}
