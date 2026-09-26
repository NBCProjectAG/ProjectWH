#include "WHCharacterAttributeSet.h"
#include "Net/UnrealNetwork.h"
#include "GameplayEffectExtension.h"
#include "WH/Characters/WHCharacter.h"

UWHCharacterAttributeSet::UWHCharacterAttributeSet()
{
	Health.SetBaseValue(100.f);
	Health.SetCurrentValue(100.f);
	MaxHealth.SetBaseValue(100.f);
	MaxHealth.SetCurrentValue(100.f);

	Mana.SetBaseValue(100.f);
	Mana.SetCurrentValue(100.f);
	MaxMana.SetBaseValue(100.f);
	MaxMana.SetCurrentValue(100.f);

	AttackPower.SetBaseValue(10.f);
	AttackPower.SetCurrentValue(10.f);
	Defense.SetBaseValue(5.f);
	Defense.SetCurrentValue(5.f);
	AttackSpeed.SetBaseValue(1.f);
	AttackSpeed.SetCurrentValue(1.f);
	MoveSpeed.SetBaseValue(600.f);
	MoveSpeed.SetCurrentValue(600.f);
	CriticalChance.SetBaseValue(0.05f);
	CriticalChance.SetCurrentValue(0.05f);

	ProjectileCount.SetBaseValue(1.f);
	ProjectileCount.SetCurrentValue(1.f);
	SkillCooldownReductionPercent.SetBaseValue(0.f);
	SkillCooldownReductionPercent.SetCurrentValue(0.f);

	Skill1Coefficient.SetBaseValue(1.f);
	Skill1Coefficient.SetCurrentValue(1.f);
	Skill2Coefficient.SetBaseValue(1.f);
	Skill2Coefficient.SetCurrentValue(1.f);
}

void UWHCharacterAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Mana, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MaxMana, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, AttackPower, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Defense, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, AttackSpeed, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MoveSpeed, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, CriticalChance, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, ProjectileCount, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, SkillCooldownReductionPercent, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill1Coefficient, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill2Coefficient, COND_OwnerOnly, REPNOTIFY_Always);
}

void UWHCharacterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetManaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxMana());
	}
	else if (Attribute == GetCriticalChanceAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 1.f);
	}
	else if (Attribute == GetAttackSpeedAttribute())
	{
		// ADR-002: 공격간격 = 기본간격 / Max(AttackSpeed, 0.1) — 0 나눗셈 방지
		NewValue = FMath::Max(NewValue, 0.1f);
	}
	else if (Attribute == GetAttackPowerAttribute() || Attribute == GetDefenseAttribute() || Attribute == GetMoveSpeedAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
	else if (Attribute == GetProjectileCountAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetSkillCooldownReductionPercentAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 0.9f);
	}
	else if (Attribute == GetSkill1CoefficientAttribute() || Attribute == GetSkill2CoefficientAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
}

void UWHCharacterAttributeSet::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Health, OldHealth);
}

void UWHCharacterAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MaxHealth, OldMaxHealth);
}

void UWHCharacterAttributeSet::OnRep_Mana(const FGameplayAttributeData& OldMana)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Mana, OldMana);
}

void UWHCharacterAttributeSet::OnRep_MaxMana(const FGameplayAttributeData& OldMaxMana)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MaxMana, OldMaxMana);
}

void UWHCharacterAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldAttackPower)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, AttackPower, OldAttackPower);
}

void UWHCharacterAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldDefense)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Defense, OldDefense);
}

void UWHCharacterAttributeSet::OnRep_AttackSpeed(const FGameplayAttributeData& OldAttackSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, AttackSpeed, OldAttackSpeed);
}

void UWHCharacterAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldMoveSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MoveSpeed, OldMoveSpeed);
}

void UWHCharacterAttributeSet::OnRep_CriticalChance(const FGameplayAttributeData& OldCriticalChance)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, CriticalChance, OldCriticalChance);
}

void UWHCharacterAttributeSet::OnRep_ProjectileCount(const FGameplayAttributeData& OldProjectileCount)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, ProjectileCount, OldProjectileCount);
}

void UWHCharacterAttributeSet::OnRep_SkillCooldownReductionPercent(const FGameplayAttributeData& OldSkillCooldownReductionPercent)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, SkillCooldownReductionPercent, OldSkillCooldownReductionPercent);
}

void UWHCharacterAttributeSet::OnRep_Skill1Coefficient(const FGameplayAttributeData& OldSkill1Coefficient)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill1Coefficient, OldSkill1Coefficient);
}

void UWHCharacterAttributeSet::OnRep_Skill2Coefficient(const FGameplayAttributeData& OldSkill2Coefficient)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill2Coefficient, OldSkill2Coefficient);
}

void UWHCharacterAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));

		if (GetHealth() <= 0.f)
		{
			AActor* AvatarActor = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
			if (AWHCharacter* Character = Cast<AWHCharacter>(AvatarActor))
			{
				Character->HandleDeath();
			}
		}
	}
}
