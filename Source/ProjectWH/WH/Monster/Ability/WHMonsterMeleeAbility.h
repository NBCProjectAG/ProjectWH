


#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHMonsterMeleeAbility.generated.h"

class UAnimMontage;
class UGameplayEffect;

UCLASS()
class PROJECTWH_API UWHMonsterMeleeAbility : public UGameplayAbility
{
    GENERATED_BODY()

public:
    UWHMonsterMeleeAbility();

    // 공격 시작
    virtual void ActivateAbility(
        const FGameplayAbilitySpecHandle Handle,
        const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo,
        const FGameplayEventData* TriggerEventData) override;

protected:
    // 몬스터별 공격 몽타주
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack")
    TObjectPtr<UAnimMontage> AttackMontage;

    // 공격 재생 속도
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack",
        meta = (ClampMin = "0.1"))
    float AttackPlayRate = 1.f;

    // 정상 종료
    UFUNCTION()
    void OnAttackCompleted();

    // 취소 또는 중단
    UFUNCTION()
    void OnAttackInterrupted();
    
    // 타격 순간에 받을 이벤트
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack")
    FGameplayTag HitEventTag;
    
    // 기존 데미지 GE 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack")
    TSubclassOf<UGameplayEffect> DamageEffectClass;
    
    // 전방 판정 거리
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack",
        meta = (ClampMin = "0.0"))
    float AttackRange = 150.f;
    
    // 판정 구체의 반지름
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack",
        meta = (ClampMin = "1.0"))
    float AttackRadius = 50.f;
    
    // 타격 이벤트 수신
    UFUNCTION()
    void OnMeleeHitEvent(FGameplayEventData Payload);
    
    // 공격 한 번당 판정 한 번
    bool bHitProcessed = false;
    
};