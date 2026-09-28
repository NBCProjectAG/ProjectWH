


#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "WHMonsterCharacterBase.generated.h"

class UWHAbilitySystemComponent;
class UWHCharacterAttributeSet;

struct FOnAttributeChangeData;

UCLASS()
class PROJECTWH_API AWHMonsterCharacterBase
	: public ACharacter
	, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHMonsterCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	
	// 서버에서 몬스터 소음 발생
	void ReportMonsterNoise(FName NoiseTag);
	
	// 사망 상태 조회
	UFUNCTION(BlueprintPure, Category = "Monster|State")
	bool IsDead() const { return bIsDead; }

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;
	
	// 서버에서 초기 스탯 적용
	void InitializeMonsterStats();

	// 시작 체력은 최대 체력과 동일하게 설정
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "1.0"))
	float InitialMaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialAttackPower = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialDefense = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialMoveSpeed = 300.f;
	
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 체력 변화 감지
	void HandleHealthChanged(const FOnAttributeChangeData& Data);

	// 서버에서 사망 처리
	virtual void HandleDeath();

	// 클라이언트에 사망 상태 도착
	UFUNCTION()
	void OnRep_IsDead();

	// 블루프린트에서 사망 연출 구현
	UFUNCTION(BlueprintImplementableEvent, Category = "Monster|State")
	void OnDeath();

	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "Monster|State")
	bool bIsDead = false;

	// 체력 변경 구독 해제용ㅇ
	FDelegateHandle HealthChangedDelegateHandle;
	
	// 반복 피해의 소음 발생 간격
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Noise",
		meta = (ClampMin = "0.0"))
	float HurtNoiseInterval = 1.f;

	// 다음 피격 소음을 낼 수 있는 시간
	double NextHurtNoiseTime = 0.0;
	
};