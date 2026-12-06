


#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "WHMonsterMeleeAbility.generated.h"

class UAnimMontage;
class UGameplayEffect;
class AWHMonsterCharacterBase;
class UWHMonsterWeaponHitbox;

USTRUCT(BlueprintType)
struct FWHMonsterMeleePattern
{
    GENERATED_BODY()

    // 패턴 구분용 이름
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName PatternName = NAME_None;

    // 현재 거리에서 실행 가능한 패턴끼리 상대 가중치로 선택한다. 0은 비활성화.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0"))
    float SelectionWeight = 1.f;

    // 같은 패턴을 다시 사용할 때까지의 시간. 0이면 기존처럼 제한 없이 선택한다.
    // 공격 시작부터 계산하며, 몬스터마다 별도로 기억한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Start", meta=(ClampMin="0.0", Units="s"))
    float PatternCooldown = 0.f;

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

    // 뛰어들기처럼 거리를 두고 쓰는 공격의 최소 시작 거리.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Start", meta=(ClampMin="0.0", Units="cm"))
    float MinStartDistance = 0.f;

    // 현재 체력이 이 비율 이하일 때 선택한다. 기본값 1은 항상 사용 가능하다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Start", meta=(ClampMin="0.0", ClampMax="1.0"))
    float MaxHealthRatio = 1.f;

    // 패턴별 판정 상자. 비워 두면 능력의 AttackHitboxId 사용.
    // 궁수의 주먹은 Fist, 활 휘두르기는 Bow처럼 나누어 쉬고 있는 무기에는 판정이 생기지 않게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
    FName HitboxId = NAME_None;

    // 원투처럼 한 패턴에서 다른 손도 사용할 때 추가할 판정 이름.
    // 각 손의 노티파이 구간은 따로 설정해서 쉬고 있는 손에는 피해가 생기지 않게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
    TArray<FName> AdditionalHitboxIds;

    // 짧게 달려드는 공격의 전진 거리. 0이면 기존 공격처럼 사용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Travel", meta=(ClampMin="0.0", Units="cm"))
    float LungeDistance = 0.f;

    // 원본 몽타주 기준 전진 시작 시점. 이때부터 방향을 고정한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Travel", meta=(ClampMin="0.0", Units="s"))
    float LungeStartTime = 0.25f;

    // 원본 몽타주 기준 전진 시간. 재생 속도를 바꾸면 실제 시간도 함께 조절된다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Travel", meta=(ClampMin="0.05", Units="s"))
    float LungeDuration = 0.45f;

    // 구체 판정을 쓰는 기존 능력에만 적용되는 전방 길이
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
    virtual bool CanStartMeleeAttack(
        const AWHMonsterCharacterBase* Monster,
        const AActor* Target) const;

protected:
    // 켜면 몸 앞 구체 대신 무기·손에 붙인 상자로만 피해를 준다.
    // 몽타주에는 WHMonsterWeaponHitWindow를 넣고 아래 이름과 맞춘다.
    // 상자가 없으면 공격을 실패시켜 잘못된 원거리 판정으로 되돌아가지 않게 한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|Hitbox")
    bool bUseWeaponHitbox = false;

    // 이 능력이 사용하는 상자 이름. 방패 돌진은 Shield, 일반 무기는 Weapon처럼 구분한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|Hitbox")
    FName AttackHitboxId = TEXT("Weapon");

    UFUNCTION()
    void OnWeaponHit(const FHitResult& Hit);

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
    // BT는 기본 객체에서 공격 거리를 검사하므로 실제 몬스터의 능력 인스턴스에서 시간을 읽는다.
    bool IsPatternReady(const AWHMonsterCharacterBase* Monster, const FWHMonsterMeleePattern& Pattern) const;

    // 기본 객체에는 기록하지 않는다. 이 몬스터가 실제로 시작한 패턴만 기록한다.
    TMap<FName, double> PatternLastStartTimes;

    // 이번 능력이 연 상자만 종료한다. 다른 공격 컴포넌트의 판정은 건드리지 않는다.
    TArray<TWeakObjectPtr<UWHMonsterWeaponHitbox>> ActiveHitboxes;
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

    // 중단되면 예약도 취소하고, 전진 중에는 캐릭터 이동 충돌을 그대로 사용한다.
    FTimerHandle PatternLungeTimerHandle;
    bool bPatternLungeStarted = false;
    void BeginPatternLunge();
    FTimerHandle MissRecoveryTimer;
    void OnBiteWindowFinished();
    void RecoverFromMissedBite();
    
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
        float InStartDistance, float InMinDistance = 0.f) const;
    
};
