#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionPhaseTwoAbility.generated.h"

class AWHMonsterCharacterBase;
class AWHChampionRoarPulse;

// 체력 절반에서 현재 연계를 끝낸 뒤 사용하는 전환 전용 대포효
// 재생 중에만 무적을 소유하고, 종료·취소 모두 GAS가 태그를 회수
// 정상 완료한 경우만 2페이즈 확정. 취소됐다면 다음 안전한 시점에 다시 시도
UCLASS()
class PROJECTWH_API UWHChampionPhaseTwoAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionPhaseTwoAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
private:
    // 몽타주 위치를 따라 방출하고 종료·취소 시 남은 파동까지 정리.
    void UpdateRoarPulses();
    FTimerHandle RoarPulseTimer;
    double NextPulseAt = 0.;
    TArray<TWeakObjectPtr<AWHChampionRoarPulse>> RoarPulses;
    UFUNCTION() void FinishRoar();
    UFUNCTION() void CancelRoar();
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    bool bRotationSaved = false;
    bool bSavedControllerYaw = false;
    bool bSavedDesiredRotation = false;
    bool bSavedOrientMovement = false;
};
