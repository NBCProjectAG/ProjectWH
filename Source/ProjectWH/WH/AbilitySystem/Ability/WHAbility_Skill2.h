#pragma once

#include "CoreMinimal.h"
#include "WHAbility_ProjectileSkill.h"
#include "WHAbility_Skill2.generated.h"

/**
 * UWHAbility_Skill2
 * Battlemage Skill 2 (Key 2): ranged magic projectile throw.
 * Assign ProjectileClass/DamageEffectClass/CastMontage and CooldownGameplayEffectClass (granting Cooldown.Skill2) in Blueprint.
 */
UCLASS()
class PROJECTWH_API UWHAbility_Skill2 : public UWHAbility_ProjectileSkill
{
	GENERATED_BODY()

public:
	UWHAbility_Skill2();
};
