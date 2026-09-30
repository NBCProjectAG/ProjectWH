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

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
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
	virtual void OnRep_SkillCooldownReductionPercent(const FGameplayAttributeData& OldSkillCooldownReductionPercent);

	UFUNCTION()
	virtual void OnRep_Skill1Coefficient(const FGameplayAttributeData& OldSkill1Coefficient);

	UFUNCTION()
	virtual void OnRep_Skill2Coefficient(const FGameplayAttributeData& OldSkill2Coefficient);

private:
	/** 서버: 실제로 바뀐 체력(최대치 초과/0 미만 제외)으로 대미지/회복/처치 통계 (RECORDS.md §3.1) */
	void RecordHealthChange(const FGameplayEffectModCallbackData& Data, float HealthBefore) const;

	float HealthBeforeExecute = 0.f;
};
