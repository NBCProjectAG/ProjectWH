#include "WHCombatStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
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

bool FWHCombatStatics::ApplyMagicDamage(
	AActor* Instigator,
	AActor* EffectCauser,
	UAbilitySystemComponent* TargetASC,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	const FGameplayTagContainer& SourceAbilityTags)
{
	if (!TargetASC || !DamageEffectClass)
	{
		return false;
	}

	UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	if (!SourceASC)
	{
		return false;
	}

	FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
	ContextHandle.AddInstigator(Instigator, EffectCauser);
	FGameplayEffectSpecHandle DamageSpec = SourceASC->MakeOutgoingSpec(DamageEffectClass, 1.0f, ContextHandle);
	if (!DamageSpec.IsValid())
	{
		return false;
	}

	const FGameplayTag MagicDamageTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Magic"), false);
	if (MagicDamageTag.IsValid())
	{
		DamageSpec.Data->AddDynamicAssetTag(MagicDamageTag);
	}
	DamageSpec.Data->CapturedSourceTags.GetSpecTags().AppendTags(SourceAbilityTags);
	TargetASC->ApplyGameplayEffectSpecToSelf(*DamageSpec.Data.Get());
	return true;
}
