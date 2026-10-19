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

	/**
	 * 코스메틱, 각 머신에서 호출: Epicenter 근처의 이 머신 로컬 플레이어 화면을 Level단계(1~5, UWHCombatSettings)로 흔든다.
	 * 0 이하 = 안 흔듦. 데디 서버는 아무것도 안 한다.
	 */
	static void PlayCameraShake(const UObject* WorldContext, int32 Level, const FVector& Epicenter);

	/**
	 * 서버에서 호출: TargetASC에 Duration초 경직 GE(UWHCombatSettings)를 붙인다. 반응은 맞는 쪽 경직 GA가 맡는다.
	 * ImpulseLevel = 휘청임 세기 단계 (1~4, 0 = 몬스터 기본값). 설정이 비었거나 Duration <= 0이면 false.
	 */
	static bool ApplyStagger(AActor* Instigator, UAbilitySystemComponent* TargetASC, float Duration, int32 ImpulseLevel = 0);
};
