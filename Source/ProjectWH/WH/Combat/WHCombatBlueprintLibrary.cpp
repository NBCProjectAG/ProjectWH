#include "WHCombatBlueprintLibrary.h"

#include "WHCombatStatics.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"

bool UWHCombatBlueprintLibrary::ApplyDamageWithRow(
	AActor* Instigator,
	AActor* EffectCauser,
	AActor* TargetActor,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	FName DamageId)
{
	if (!IsValid(Instigator) || !Instigator->HasAuthority())
	{
		return false;
	}

	UAbilitySystemComponent* TargetASC =
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor);

	return FWHCombatStatics::ApplyMagicDamage(
		Instigator, EffectCauser, TargetASC, DamageEffectClass,
		FGameplayTagContainer(), DamageId);
}
