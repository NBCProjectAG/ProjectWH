#include "WHAbilitySystemComponent.h"

UWHAbilitySystemComponent::UWHAbilitySystemComponent()
{
	SetIsReplicated(true);
	SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}
