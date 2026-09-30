#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "WHBossMonsterBase.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UWHCharacterAttributeSet;
class UBehaviorTree;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHBossHealthChanged, float, Health, float, MaxHealth);

UCLASS(Blueprintable)
class PROJECTWH_API AWHBossMonsterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHBossMonsterBase();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Boss|Stats")
	float GetHealth() const;
	UFUNCTION(BlueprintPure, Category = "Boss|Stats")
	float GetMaxHealth() const;
	UFUNCTION(BlueprintPure, Category = "Boss|Stats")
	float GetHealthPercent() const;
	UFUNCTION(BlueprintPure, Category = "Boss|State")
	bool IsDead() const { return bIsDead; }

	FORCEINLINE UBehaviorTree* GetBehaviorTree() const { return BehaviorTree; }
	
	// 체력이나 최대 체력이 변경될 때 UI 등에 알림을 보내기 위한 블루프린트 바인딩 가능 다중 캐스트 델리게이트
	UPROPERTY(BlueprintAssignable, Category = "Boss|Stats")
	FWHBossHealthChanged OnHealthChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	// 서버 전용
	virtual void HandleDeath();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|GAS")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "1.0"))
	float InitialMaxHealth = 5000.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialAttackPower = 50.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialDefense = 10.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Stats", meta = (ClampMin = "0.0"))
	float InitialMoveSpeed = 300.f;

	// 보스 생성 시 기본으로 주어질 BP 어빌리티 목록
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Abilities")
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;

	// 서버 전용. GAS 초기화 및 어빌리티 부여 완료 후 페이즈 시작, BGM 재생 등의 연출을 처리할 수 있게 호출
	UFUNCTION(BlueprintImplementableEvent, Category = "Boss")
	void OnBossReady();
	// 서버 및 각 관련 클라이언트에서 한 번씩 실행. 여기서 사망 연출 구현
	UFUNCTION(BlueprintImplementableEvent, Category = "Boss")
	void OnDeath();

	// 서버에서 값이 변경되면 클라이언트로 복제되며, 복제 시 OnRep_IsDead 함수가 자동 호출
	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "Boss|State")
	bool bIsDead = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;
	
private:
	void InitializeStats();
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void HandleMaxHealthChanged(const FOnAttributeChangeData& Data);
	void HandleMoveSpeedChanged(const FOnAttributeChangeData& Data);
	
	// 서버, 클라 공통으로 사망처리
	void ApplyDeathState();
	
	//클라에서 bIsDead 변수를 네트워크로 전달받았을 때 호출
	UFUNCTION()
	void OnRep_IsDead();

	// 중복 사망 처리(애니메이션 mid-stream, 캡슐 끄기 등)를 방지
	bool bDeathStateApplied = false;
	
	FDelegateHandle HealthDelegateHandle;
	FDelegateHandle MaxHealthDelegateHandle;
	FDelegateHandle MoveSpeedDelegateHandle;
};
