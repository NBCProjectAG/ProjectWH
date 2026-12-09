#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "WHCharacterAttributeSet.generated.h"

#define WH_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

UCLASS()
class PROJECTWH_API UWHCharacterAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UWHCharacterAttributeSet();

	/** 서버: 피해 계산이 치명타를 굴린 직후 표시. 바로 이어지는 체력 반영에서 전투 숫자 색을 고르고 지운다 */
	void MarkPendingCriticalHit(bool bCritical) const { bPendingCriticalHit = bCritical; }

	// 모두에게 복제 — 보스/파티원 체력바(HUD)가 다른 클라이언트에서도 보여야 함
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Attributes")
	FGameplayAttributeData Health;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Attributes")
	FGameplayAttributeData MaxHealth;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, MaxHealth)

	// 소유 클라이언트 전용 — 본인 화면에만 필요 (다른 플레이어 마나/스태미나는 HUD에 안 나옴)
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Mana, Category = "Attributes")
	FGameplayAttributeData Mana;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Mana)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxMana, Category = "Attributes")
	FGameplayAttributeData MaxMana;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, MaxMana)

	// 전투 스탯 — 데미지/판정은 서버가 계산해서 GameplayCue로 결과만 뿌리므로 소유 클라이언트 전용으로 충분
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AttackPower, Category = "Attributes")
	FGameplayAttributeData AttackPower;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, AttackPower)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Defense, Category = "Attributes")
	FGameplayAttributeData Defense;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Defense)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AttackSpeed, Category = "Attributes")
	FGameplayAttributeData AttackSpeed;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, AttackSpeed)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MoveSpeed, Category = "Attributes")
	FGameplayAttributeData MoveSpeed;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, MoveSpeed)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CriticalChance, Category = "Attributes")
	FGameplayAttributeData CriticalChance;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, CriticalChance)

	// Shared augment tree attributes — read by both GA_WHBasicAttack and skill abilities so a
	// "공용트리" augment upgrades basic attack and skills together (see GAS_AUGMENT_SYSTEM.md 2.4)
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ProjectileCount, Category = "Attributes")
	FGameplayAttributeData ProjectileCount;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, ProjectileCount)

	// 투사체(SpawnFannedProjectiles: 기본 공격·스킬1)에만 더하는 수. 스킬2 장판 수엔 안 들어간다 (유물 300012)
	// 음수도 된다 (공용 증강 3단계: 공용 8 + 전용 -1 = 투사체 7). 합계는 쓰는 쪽에서 1 이상으로 막는다
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ProjectileBonusCount, Category = "Attributes")
	FGameplayAttributeData ProjectileBonusCount;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, ProjectileBonusCount)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_SkillCooldownReductionPercent, Category = "Attributes")
	FGameplayAttributeData SkillCooldownReductionPercent;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, SkillCooldownReductionPercent)

	// Per-skill damage coefficients (1.0 = 100%) — set by the Amplify/Persistent augment tree GEs,
	// isolated per skill so a Skill1 augment never affects Skill2 or basic attack damage.
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Skill1Coefficient, Category = "Attributes")
	FGameplayAttributeData Skill1Coefficient;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Skill1Coefficient)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Skill2Coefficient, Category = "Attributes")
	FGameplayAttributeData Skill2Coefficient;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Skill2Coefficient)

	// 피해 계산 (ProjectWH-Docs/gameplay/COMBAT_DAMAGE_BALANCE_DESIGN.md 2.1)
	// 치명타 피해 배율 (1.5 = 150%). 확률은 CriticalChance
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CriticalDamage, Category = "Attributes")
	FGameplayAttributeData CriticalDamage;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, CriticalDamage)

	// 합 칸: 피해 증가 % (0.2 = +20%). 전부 더한 뒤 1을 더해 곱한다. 칸별·대상 등급별은 해당할 때만 더함
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageIncrease, Category = "Attributes")
	FGameplayAttributeData DamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, DamageIncrease)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BasicAttackDamageIncrease, Category = "Attributes")
	FGameplayAttributeData BasicAttackDamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, BasicAttackDamageIncrease)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Skill1DamageIncrease, Category = "Attributes")
	FGameplayAttributeData Skill1DamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Skill1DamageIncrease)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Skill2DamageIncrease, Category = "Attributes")
	FGameplayAttributeData Skill2DamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, Skill2DamageIncrease)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_EliteDamageIncrease, Category = "Attributes")
	FGameplayAttributeData EliteDamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, EliteDamageIncrease)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BossDamageIncrease, Category = "Attributes")
	FGameplayAttributeData BossDamageIncrease;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, BossDamageIncrease)

	// 맞는 쪽: 받는 피해 감소 (0.2 = 20% 덜 받음). 몬스터는 능력치 표에서, 플레이어는 효과로
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageReduction, Category = "Attributes")
	FGameplayAttributeData DamageReduction;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, DamageReduction)

	// 맞는 쪽: 받는 피해 배율 (보스 그로기 1.5, 피해 감소 버프 0.7 등). 기본 1
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageTakenMultiplier, Category = "Attributes")
	FGameplayAttributeData DamageTakenMultiplier;
	WH_ATTRIBUTE_ACCESSORS(UWHCharacterAttributeSet, DamageTakenMultiplier)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual bool PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

protected:
	UFUNCTION()
	virtual void OnRep_Health(const FGameplayAttributeData& OldHealth);

	UFUNCTION()
	virtual void OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth);

	UFUNCTION()
	virtual void OnRep_Mana(const FGameplayAttributeData& OldMana);

	UFUNCTION()
	virtual void OnRep_MaxMana(const FGameplayAttributeData& OldMaxMana);

	UFUNCTION()
	virtual void OnRep_AttackPower(const FGameplayAttributeData& OldAttackPower);

	UFUNCTION()
	virtual void OnRep_Defense(const FGameplayAttributeData& OldDefense);

	UFUNCTION()
	virtual void OnRep_AttackSpeed(const FGameplayAttributeData& OldAttackSpeed);

	UFUNCTION()
	virtual void OnRep_MoveSpeed(const FGameplayAttributeData& OldMoveSpeed);

	UFUNCTION()
	virtual void OnRep_CriticalChance(const FGameplayAttributeData& OldCriticalChance);

	UFUNCTION()
	virtual void OnRep_ProjectileCount(const FGameplayAttributeData& OldProjectileCount);

	UFUNCTION()
	virtual void OnRep_ProjectileBonusCount(const FGameplayAttributeData& OldProjectileBonusCount);

	UFUNCTION()
	virtual void OnRep_SkillCooldownReductionPercent(const FGameplayAttributeData& OldSkillCooldownReductionPercent);

	UFUNCTION()
	virtual void OnRep_Skill1Coefficient(const FGameplayAttributeData& OldSkill1Coefficient);

	UFUNCTION()
	virtual void OnRep_Skill2Coefficient(const FGameplayAttributeData& OldSkill2Coefficient);

	UFUNCTION()
	virtual void OnRep_CriticalDamage(const FGameplayAttributeData& OldCriticalDamage);

	UFUNCTION()
	virtual void OnRep_DamageIncrease(const FGameplayAttributeData& OldDamageIncrease);

	UFUNCTION()
	virtual void OnRep_BasicAttackDamageIncrease(const FGameplayAttributeData& OldBasicAttackDamageIncrease);

	UFUNCTION()
	virtual void OnRep_Skill1DamageIncrease(const FGameplayAttributeData& OldSkill1DamageIncrease);

	UFUNCTION()
	virtual void OnRep_Skill2DamageIncrease(const FGameplayAttributeData& OldSkill2DamageIncrease);

	UFUNCTION()
	virtual void OnRep_EliteDamageIncrease(const FGameplayAttributeData& OldEliteDamageIncrease);

	UFUNCTION()
	virtual void OnRep_BossDamageIncrease(const FGameplayAttributeData& OldBossDamageIncrease);

	UFUNCTION()
	virtual void OnRep_DamageReduction(const FGameplayAttributeData& OldDamageReduction);

	UFUNCTION()
	virtual void OnRep_DamageTakenMultiplier(const FGameplayAttributeData& OldDamageTakenMultiplier);

private:
	/** 체력 감소가 자기 소모(Damage.Type.SelfCost 에셋 태그, 유물 체력 소모)인가 */
	static bool IsSelfCost(const FGameplayEffectModCallbackData& Data);

	/** 서버: 실제로 바뀐 체력(최대치 초과/0 미만 제외)으로 대미지/회복/처치 통계 (RECORDS.md §3.1) */
	void RecordHealthChange(const FGameplayEffectModCallbackData& Data, float HealthBefore) const;

	/** 서버: 입힌 피해는 때린 플레이어에게, 받은 피해·회복은 맞은 플레이어에게 머리 위 숫자를 보낸다 */
	void SendCombatText(const FGameplayEffectModCallbackData& Data, float HealthBefore, bool bCritical) const;

	/** 서버: 플레이어가 몬스터에게 피해를 입혔으면 Message.Combat.HitDealt (튜토리얼 목표 감지) */
	void BroadcastHitDealt(const FGameplayEffectModCallbackData& Data, float HealthBefore) const;

	float HealthBeforeExecute = 0.f;

	/** 피해 계산(Execution) → PostGameplayEffectExecute 사이에만 쓰는 치명타 표시 */
	mutable bool bPendingCriticalHit = false;
};
