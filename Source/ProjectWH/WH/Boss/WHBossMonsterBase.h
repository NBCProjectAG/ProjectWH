#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "WHBossMonsterBase.generated.h"

class UBehaviorTree;
class AWHBossArena;
class UWHCharacterAttributeSet;
class UGameplayEffect;
class UWHGA_BossCharge;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHBossHealthChanged, float, Health, float, MaxHealth);

UCLASS(Blueprintable)
class PROJECTWH_API AWHBossMonsterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHBossMonsterBase();
	
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	
	UBehaviorTree* GetBehaviorTree() const { return BehaviorTree; }
	AWHBossArena* GetCombatArea() const { return CombatArea; }
	
protected:
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<AWHBossArena> CombatArea;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|GAS")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|GAS")
	TSubclassOf<UWHGA_BossCharge> BossChargeAbilityClass;

	void GiveBossAbilities();
	
	/**  Stats  **/
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "1.0"))
	float InitialMaxHealth = 1000.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialAttackPower = 50.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialDefense = 5.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialMoveSpeed = 300.f;

	void InitializeBossStats();
};
