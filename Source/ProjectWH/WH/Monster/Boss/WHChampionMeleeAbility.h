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

    // 현재 보스 인스턴스의 쿨타임까지 포함한 일반 근접 후보 검사.
    // 달려 내려찍기만 닿지만 재사용이 막힌 거리에서는 공격 실패를 반복하지 않고 더 접근한다.
    bool CanStartAvailableMeleeAttack(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;

    // 일반 근접 공격이 정상 종료된 직후에만 행동 트리에서 호출
    // 사거리·측후방 각도·전용 쿨타임을 만족하면 다음 발동을 빠른 단타로 예약
    bool RequestQuickTurnFollowup(AWHMonsterCharacterBase* Monster, AActor* Target);
    // 발동 실패 시 예약이 다음 일반 공격까지 남지 않도록 반드시 해제
    bool ShouldFollowWithKick() const { return bKickComboActive; }
    void ClearQuickTurnRequest() { bQuickTurnRequested = false; }


protected:
    // 짧게 달려 내려찍는 패턴 이름. 목록에서 이름을 바꾸면 이 값도 같이 맞춘다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|RunningSlam")
    FName RunningSlamPattern = TEXT("ShortRunningSlam");
    // 발동 시점부터 다음 사용까지의 시간. 쿨타임이 끝나도 다른 검 공격을 한 번 사용해야 다시 선택한다.
    // 멀리서 이 기술 하나만 반복하는 것을 막고 일반 근접전으로 들어오게 한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|RunningSlam", meta=(ClampMin="0.0", Units="s"))
    float RunningSlamCooldown = 6.f;

    // 빠른 단타 이름. 이 패턴만 준비 구간에 방향을 맞추고 베기 시작부터 고정
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn")
    FName QuickTurnPattern = TEXT("QuickTurnStrike");
    // 몽타주 시간 기준. 판정 시작보다 앞에 두어 검을 내릴 때는 더 이상 추적하지 않음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn", meta=(ClampMin="0.0", Units="s"))
    float QuickTurnEndTime = .6f;
    // 실제 시간 1초에 회전할 각도. 순간 회전 대신 준비 자세 안에서 빠르게 방향 전환
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn", meta=(ClampMin="0.0"))
    float QuickTurnSpeed = 540.f;
    // 빠른 단타 시작부터 다음 사용까지의 시간. 무작위 선택과 즉시 연계가 같은 쿨타임을 공유
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn", meta=(ClampMin="0.0", Units="s"))
    float QuickTurnCooldown = 3.f;
    // 공격 종료 시 중심 사이 거리. 패턴의 Start Distance보다 멀면 발동하지 않음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn", meta=(ClampMin="0.0", Units="cm"))
    float QuickTurnFollowupDistance = 120.f;
    // 정면을 0도로 보고 이 각도 밖의 옆·뒤만 대응. 기본은 좌우 60도 밖
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Attack|QuickTurn", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
    float QuickTurnFollowupAngle = 60.f;

    // 이 이름의 패턴은 연격 사이에 방향 보정. 빠른 단타는 위 QuickTurn 설정 사용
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
    bool IsPatternAvailable(const FWHMonsterMeleePattern& Pattern, float Distance, double Now,
        bool bForceQuickTurn, bool bCanKickCombo) const;
    // 보스마다 따로 보관. 커밋 후 재생을 요청한 패턴을 기록하며 다른 보스의 선택에 영향을 주지 않는다.
    FName LastMeleePattern = NAME_None;
    double NextRunningSlamTime = 0.;
    static float CalculateTrackingYaw(float StartYaw, float CurrentYaw, float TargetYaw, float MaxAngle, float MaxStep);
    void UpdateComboTracking();
    void StopComboTracking();
    FTimerHandle ComboTrackingTimer;
    TWeakObjectPtr<AActor> ComboTarget;
    TWeakObjectPtr<UAnimMontage> ComboMontage;
    float ComboStartYaw = 0.f;
    // 이번 공격에서 사용할 구간과 속도. 기존 연격 설정과 빠른 단타 설정을 분리
    float ActiveTrackingStart = 0.f;
    float ActiveTrackingEnd = 0.f;
    float ActiveTrackingAngle = 0.f;
    float ActiveTrackingSpeed = 0.f;
    // 이번 검 공격이 발차기 연계용 패턴인지 종료 뒤 태스크에 전달
    bool bKickComboActive = false;
    bool bQuickTurnActive = false;
    bool bQuickTurnRequested = false;
    // 능력 인스턴스별로 보관하므로 보스끼리 쿨타임이 섞이지 않음
    double NextQuickTurnTime = 0.;
    double LastComboTrackingTime = 0.0;
    // 검의 타격이 끝난 블렌드 아웃에서 유효한 근거리 대상에게만 발차기를 연결
    // Idle까지 전부 돌아온 뒤 다시 준비하는 공백을 줄임
    UFUNCTION() void BlendIntoKick();
    UFUNCTION() void FinishSwordAttack();
    UFUNCTION() void CancelSwordAttack();
    TWeakObjectPtr<UWHMonsterWeaponHitbox> SwordHitbox;
    TWeakObjectPtr<ACharacter> Attacker;
    bool bRotationSaved = false;
    bool bSavedControllerYaw = false;
    bool bSavedDesiredRotation = false;
    bool bSavedOrientMovement = false;
};
