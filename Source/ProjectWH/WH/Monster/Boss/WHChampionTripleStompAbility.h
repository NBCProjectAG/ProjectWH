#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionTripleStompAbility.generated.h"
class AWHMonsterCharacterBase;
class AWHChampionLandingShockwave;
class UAnimMontage;

// 2페이즈 전용 3연속 광역 발구르기. 한 몽타주를 끝까지 재생하며 3초·5초 간격을 유지.
// 피해는 발 착지 때 한꺼번에 주지 않고, 각 파동이 플레이어에 도착할 때 한 번씩 적용.
// 점프 높이·회피 무적은 파동 쪽에서 검사. 일반 단발 발구르기에는 영향 없음.
UCLASS()
class PROJECTWH_API UWHChampionTripleStompAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionTripleStompAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo,const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo,bool bReplicateEndAbility,bool bWasCancelled) override;
    // 모션 원본의 실제 착지 시각. 타이머 경과가 아니라 몽타주 재생 위치와 맞춰 판정.
    static float ImpactTime(int32 Index);
private:
    void UpdateStomps();
    void SpawnWave(int32 Index);
    UFUNCTION() void CompleteStomps();
    UFUNCTION() void CancelStomps();
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> Montage;
    // 취소·사망 시 아직 퍼지는 이 능력의 파동만 제거. 정상 종료 시 남은 파동은 끝까지 진행.
    TArray<TWeakObjectPtr<AWHChampionLandingShockwave>> Waves;
    FTimerHandle UpdateTimer;
    int32 NextImpact=0;
    bool bSavedSettings=false,bSavedYaw=false,bSavedDesired=false,bSavedOrient=false;
    uint8 SavedMode=0,SavedCustomMode=0;
};
