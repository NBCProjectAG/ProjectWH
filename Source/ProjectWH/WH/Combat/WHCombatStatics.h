#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class AActor;
class UAbilitySystemComponent;
class UGameplayEffect;
struct FGameplayEffectSpecHandle;

/**
 * FWHCombatStatics
 * Shared combat-resolution helpers used by both GameplayAbilities (melee) and plain actors like AWHProjectile (ranged),
 * so the "resolve tag -> check -> apply effect" pattern isn't duplicated between the two hit-resolution paths.
 */
class PROJECTWH_API FWHCombatStatics
{
public:
	/** Returns CachedTag if valid, otherwise re-requests FallbackTagName (used when a BP-configurable tag member wasn't set). */
	static FGameplayTag ResolveTag(const FGameplayTag& CachedTag, const TCHAR* FallbackTagName);

	/** Returns true if TargetASC currently has the State.Buff.Invulnerable tag. */
	static bool IsInvulnerable(UAbilitySystemComponent* TargetASC);

	/** If TargetASC has ParryTelegraphTag, applies StaggerSpec (if valid) to itself and logs the counter. Returns true if the parry telegraph was matched. */
	static bool TryApplyParryStagger(
		UAbilitySystemComponent* TargetASC,
		const FGameplayTag& ParryTelegraphTag,
		const FGameplayEffectSpecHandle& StaggerSpec,
		const AActor* TargetActor);

	/**
	 * Builds and applies a magic-damage GameplayEffectSpec from Instigator to TargetASC, tagging it
	 * Combat.Damage.Magic and stamping SourceAbilityTags (so Skill1/Skill2 augment coefficients can
	 * identify which skill dealt the hit). Returns false if Instigator has no ASC or the spec is invalid.
	 */
	static bool ApplyMagicDamage(
		AActor* Instigator,
		AActor* EffectCauser,
		UAbilitySystemComponent* TargetASC,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		const FGameplayTagContainer& SourceAbilityTags);
};
