#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WHGoblinShieldMeleeAbility.generated.h"
class UWHGoblinShieldRushComponent;
// 방패병 전용 공격 선택. 가까우면 부모의 검 공격, 준비된 중거리에서는 방패 돌진.
UCLASS()
class PROJECTWH_API UWHGoblinShieldMeleeAbility : public UWHMonsterMeleeAbility
{
    GENERATED_BODY()
public:
    virtual bool CanStartMeleeAttack(const AWHMonsterCharacterBase* Monster,const AActor* Target) const override;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,const FGameplayAbilityActivationInfo ActivationInfo,const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,const FGameplayAbilityActivationInfo ActivationInfo,bool bReplicateEndAbility,bool bWasCancelled) override;
private:
    bool CanRush(const AWHMonsterCharacterBase* Monster,const AActor* Target) const;
    void TickRush();
    UFUNCTION() void OnRushHit(const FHitResult& Hit);
    TWeakObjectPtr<AWHMonsterCharacterBase> Rusher;
    TWeakObjectPtr<UWHGoblinShieldRushComponent> Settings;
    TWeakObjectPtr<UWHMonsterWeaponHitbox> ShieldBox;
    FTimerHandle RushTimer;
    double StartedAt=0.;
    uint16 MotionId=0;
    bool bRushing=false;
    bool bSavedYaw=false,bSavedDesired=false,bSavedOrient=false;
    uint8 SavedRootMotionMode=0;
};
