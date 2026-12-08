#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WHCosmicStatics.generated.h"

class AWHCosmicCollapse;
class UAbilitySystemComponent;

/** How a Cosmic skill's star "dies" — picked per skill at T3 (Supernova / BlackHole / Pulsar row). */
UENUM(BlueprintType)
enum class EWHCosmicFateType : uint8
{
	None,
	Supernova,
	BlackHole,
	Pulsar
};

/**
 * Cosmic element rules shared by its projectiles, fields, satellites and collapses. Server-only.
 * "Mass" = stacks of UWHCosmicSettings::MassEffectClass on an enemy. Reaching the collapse
 * threshold (see AddMass) removes every stack and turns the enemy into a short-lived gravity
 * point (AWHCosmicCollapse). All tuning values live in UWHCosmicSettings / the GE / actor BPs.
 */
class PROJECTWH_API FWHCosmicStatics
{
public:
	/** Hostile, damageable target for Instigator (has an ASC, not on Instigator's team, not invulnerable). */
	static bool IsEnemy(const AActor* Instigator, AActor* Target);

	/** Every IsEnemy pawn within Radius of Center. */
	static void GatherEnemiesInRadius(const AActor* Instigator, const UWorld* World, const FVector& Center, float Radius, TArray<AActor*>& OutEnemies);

	/** Bosses and anything without a CharacterMovement aren't dragged by gravity. */
	static bool CanBePulled(const AActor* Target);

	static int32 GetMass(AActor* Target);

	/**
	 * Adds Amount mass stacks to Target. If that reaches the collapse threshold (settings; lower
	 * with Pulsar resonance) and bCanCollapse, the stacks are consumed and CollapseClass is spawned on Target,
	 * carrying the same damage GE/source tags. Returns true if Target collapsed.
	 * bCanCollapse false (basic attack) only stacks — the next collapsing hit sets it off.
	 */
	static bool AddMass(
		AActor* Instigator,
		AActor* Target,
		int32 Amount,
		TSubclassOf<AWHCosmicCollapse> CollapseClass,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		const FGameplayTagContainer& SourceAbilityTags,
		bool bCanCollapse = true);

	/** Removes every mass stack on Target and collapses it right away (regardless of count). */
	static void ForceCollapse(
		AActor* Instigator,
		AActor* Target,
		TSubclassOf<AWHCosmicCollapse> CollapseClass,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		const FGameplayTagContainer& SourceAbilityTags);

	/** Spawns a collapse at Location. CollapsedTarget (optional) is the enemy it burst out of. DamageScale multiplies its damage. */
	static void SpawnCollapse(
		AActor* Instigator,
		const FVector& Location,
		AActor* CollapsedTarget,
		TSubclassOf<AWHCosmicCollapse> CollapseClass,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		const FGameplayTagContainer& SourceAbilityTags,
		float DamageScale = 1.f);

	/** Skill1 (true) / Skill2 (false) T3 fate the instigator picked, from its applied augment nodes. */
	static EWHCosmicFateType GetFate(const AActor* Instigator, bool bSkill1);

	/** Both skills share the same T3 fate ("binary star resonance"); None if they differ or aren't T3 yet. */
	static EWHCosmicFateType GetResonance(const AActor* Instigator);

	/** Moves Target toward Center by up to Speed * DeltaSeconds, stopping PullStopDistance short (swept, server-authoritative). */
	static void PullToward(AActor* Target, const FVector& Center, float Speed, float DeltaSeconds);
};
