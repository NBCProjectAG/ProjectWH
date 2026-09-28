#pragma once

#include "CoreMinimal.h"
#include "WHAbility_ProjectileSkill.h"
#include "WHAbility_Skill1.generated.h"

/**
 * UWHAbility_Skill1
 * Battlemage Skill 1 (Key 1): ranged magic projectile throw.
 * Assign ProjectileClass/DamageEffectClass/CastMontage and CooldownGameplayEffectClass (granting Cooldown.Skill1) in Blueprint.
 */
UCLASS()
class PROJECTWH_API UWHAbility_Skill1 : public UWHAbility_ProjectileSkill
{
	GENERATED_BODY()

public:
	UWHAbility_Skill1();
};
