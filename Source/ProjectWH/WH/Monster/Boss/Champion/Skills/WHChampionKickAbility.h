#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionKickAbility.generated.h"

class AWHMonsterCharacterBase;
class UWHMonsterWeaponHitbox;

// 검 공격 뒤 가슴을 발바닥으로 밀어내는 챔피언 전용 능력
// 발의 공용 히트박스가 닿은 순간에만 피해와 밀어내기 적용. 플레이어 코드는 수정하지 않음
// 회피 무적이면 둘 다 무시하고, 정상 종료 뒤 돌진 여부는 전투 태스크가 결정
UCLASS()
class PROJECTWH_API UWHChampionKickAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionKickAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
private:
    UFUNCTION() void ApplyKickHit(const FHitResult& Hit);
    UFUNCTION() void FinishKick();
    UFUNCTION() void CancelKick();
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    UPROPERTY(Transient) TObjectPtr<UWHMonsterWeaponHitbox> FootHitbox;
    // 공격 중 이동 방향에 따라 몸이 돌아가지 않게 잠근 뒤 원래 설정으로 복구
    bool bRotationSaved = false;
    bool bSavedControllerYaw = false;
    bool bSavedDesiredRotation = false;
    bool bSavedOrientMovement = false;
};
