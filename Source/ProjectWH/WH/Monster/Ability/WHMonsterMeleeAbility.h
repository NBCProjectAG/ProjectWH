


#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "WHMonsterMeleeAbility.generated.h"

class UAnimMontage;
class UGameplayEffect;
class AWHMonsterCharacterBase;

USTRUCT(BlueprintType)
struct FWHMonsterMeleePattern
{
    GENERATED_BODY()

    // 패턴 구분용 이름
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName PatternName = NAME_None;

    // 현재 거리에서 실행 가능한 패턴끼리 상대 가중치로 선택한다. 0은 비활성화.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0.0"))
    float SelectionWeight = 1.f;

    // 공격 모션
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TObjectPtr<UAnimMontage> Montage = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        meta = (ClampMin = "0.1"))
    float PlayRate = 1.f;

    // 공격 시작 거리: 두 캐릭터 중심 사이의 수평 거리
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Start",
        meta = (ClampMin = "0.0", Units = "cm"))
    float StartDistance = 250.f;

    // 현재 구체 판정의 전방 길이
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Hit",
        meta = (ClampMin = "0.0", Units = "cm"))
    float Range = 150.f;

    // 현재 구체 판정의 반지름
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Hit",
        meta = (ClampMin = "1.0", Units = "cm"))
    float Radius = 50.f;
};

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
    
    // 공격 종료 시 회전 설정 복원
    virtual void EndAbility(
        const FGameplayAbilitySpecHandle Handle,
        const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo,
        bool bReplicateEndAbility,
        bool bWasCancelled) override;
    
    // 거리·높이·가림을 확인해 공격 시작 가능 여부 판단
    bool CanStartMeleeAttack(
        const AWHMonsterCharacterBase* Monster,
        const AActor* Target) const;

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

    // 타격 표(DT_WHDamage) 줄: 이 공격의 계수·성질
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Attack")
    FName DamageId;
    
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
    
    // 공격 시작 방향 기준 좌우 허용 각도
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
        Category = "Monster|Attack|Rotation",
        meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float AttackTurnMaxAngle = 30.f;

    // 공격 중 회전 속도: 초당 각도
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
        Category = "Monster|Attack|Rotation",
        meta = (ClampMin = "0.0"))
    float AttackTurnSpeed = 90.f;
    
    // 공격 가능한 최대 발밑 높이 차이
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
        Category = "Monster|Attack",
        meta = (ClampMin = "0.0"))
    float AttackMaxHeightDifference = 80.f;
    
    // 비어 있으면 기존 단일 공격 설정 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
        Category = "Monster|Attack")
    TArray<FWHMonsterMeleePattern> AttackPatterns;
    
private:
    // 회전을 고정한 몬스터
    TWeakObjectPtr<AWHMonsterCharacterBase> RotationLockedMonster;

    // 공격 전 회전 설정
    bool bSavedUseControllerRotationYaw = false;
    bool bSavedUseControllerDesiredRotation = false;
    bool bSavedOrientRotationToMovement = false;

    // 회전 설정 저장 여부
    bool bRotationLocked = false;
    
    // 이번 공격에서 따라볼 대상
    TWeakObjectPtr<AActor> AttackTurnTarget;

    // 공격 시작 방향
    float AttackStartYaw = 0.f;

    // 회전 갱신 시간
    double LastAttackTurnTime = 0.0;

    // 공격 중 회전 갱신
    FTimerHandle AttackTurnTimerHandle;
    void UpdateAttackRotation();
    
    // 공격 시작 시 선택하고 종료까지 유지
    UPROPERTY(Transient)
    FWHMonsterMeleePattern ActiveAttackPattern;

    // 현재 대상에게 사용할 수 있는 패턴 선택
    bool SelectAttackPattern(
        const AWHMonsterCharacterBase* Monster,
        const AActor* Target);

    // 거리·높이·가림을 검사
    bool CanStartMeleeAttackWithDistance(
        const AWHMonsterCharacterBase* Monster,
        const AActor* Target,
        float InStartDistance) const;
    
};
