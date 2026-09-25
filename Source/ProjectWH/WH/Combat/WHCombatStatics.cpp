#include "WHCombatStatics.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

FGameplayTag FWHCombatStatics::ResolveTag(const FGameplayTag& CachedTag, const TCHAR* FallbackTagName)
{
	return CachedTag.IsValid() ? CachedTag : FGameplayTag::RequestGameplayTag(FallbackTagName, false);
}

bool FWHCombatStatics::IsInvulnerable(UAbilitySystemComponent* TargetASC)
{
	if (!TargetASC)
	{
		return false;
	}

	const FGameplayTag InvulnerableTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);
	return InvulnerableTag.IsValid() && TargetASC->HasMatchingGameplayTag(InvulnerableTag);
}

bool FWHCombatStatics::TryApplyParryStagger(
	UAbilitySystemComponent* TargetASC,
	const FGameplayTag& ParryTelegraphTag,
	const FGameplayEffectSpecHandle& StaggerSpec,
	const AActor* TargetActor)
{
	if (!TargetASC || !ParryTelegraphTag.IsValid() || !TargetASC->HasMatchingGameplayTag(ParryTelegraphTag))
	{
		return false;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[WHCombat] Parry counter triggered on %s"), *GetNameSafe(TargetActor));

	if (StaggerSpec.IsValid())
	{
		TargetASC->ApplyGameplayEffectSpecToSelf(*StaggerSpec.Data.Get());
	}

	return true;
}
