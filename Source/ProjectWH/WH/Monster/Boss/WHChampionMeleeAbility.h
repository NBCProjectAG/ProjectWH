#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WHChampionMeleeAbility.generated.h"

class UWHMonsterWeaponHitbox;
class ACharacter;

// 기존 근접 능력의 패턴 설정과 공격 가능 거리 검사를 재사용하는 챔피언 전용 능력
// 실제 타격은 전방 구체 대신 Weapon 아래의 WHMonsterWeaponHitbox가 담당
// 몽타주에는 Monster Weapon Hit Window만 배치. 기존 MeleeHit 이벤트는 사용하지 않음
UCLASS()
class PROJECTWH_API UWHChampionMeleeAbility : public UWHMonsterMeleeAbility
{
    GENERATED_BODY()
public:
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

    // 검과 실제로 겹친 플레이어에게만 기존 DamageEffectClass 적용
    // 공격력과 방어 계산은 공용 전투 로직 그대로 사용
    UFUNCTION()
    void ApplySwordHit(const FHitResult& Hit);

protected:
    // 이 이름의 패턴만 연격 사이에 방향 보정. 단타는 기존처럼 방향 고정
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|ComboTracking")
    FName ComboTrackingPattern = TEXT("SwingAndSlam");

    // 몽타주 시간 기준. 1타 판정이 끝난 뒤부터 2타를 내리치기 전까지만 추적
    // 재생 속도가 달라도 같은 동작 구간에서 회전하며, 타격 판정 중에는 회전하지 않음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|ComboTracking", meta=(ClampMin="0.0", Units="s"))
    float ComboTrackingStartTime = 2.05f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|ComboTracking", meta=(ClampMin="0.0", Units="s"))
    float ComboTrackingEndTime = 3.55f;

    // 최초 공격 방향에서 좌우로 허용할 최대 각도. 60이면 왼쪽 60도~오른쪽 60도
    // 매 프레임 기준을 바꾸지 않으므로 플레이어가 등 뒤로 돌아도 계속 따라 돌지 않음. 0은 추적 끄기
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|ComboTracking", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
    float ComboTrackingMaxAngle = 60.f;

    // 실제 시간 1초에 회전할 각도. 순간적으로 방향을 꺾지 않고 이 속도로 따라감
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|ComboTracking", meta=(ClampMin="0.0"))
    float ComboTrackingTurnSpeed = 90.f;

private:
    friend class FWHChampionComboTrackingTest;
    static float CalculateTrackingYaw(float StartYaw, float CurrentYaw, float TargetYaw, float MaxAngle, float MaxStep);
    void UpdateComboTracking();
    void StopComboTracking();
    FTimerHandle ComboTrackingTimer;
    TWeakObjectPtr<AActor> ComboTarget;
    TWeakObjectPtr<UAnimMontage> ComboMontage;
    float ComboStartYaw = 0.f;
    double LastComboTrackingTime = 0.0;
    UFUNCTION() void FinishSwordAttack();
    UFUNCTION() void CancelSwordAttack();
    TWeakObjectPtr<UWHMonsterWeaponHitbox> SwordHitbox;
    TWeakObjectPtr<ACharacter> Attacker;
    bool bRotationSaved = false;
    bool bSavedControllerYaw = false;
    bool bSavedDesiredRotation = false;
    bool bSavedOrientMovement = false;
};
