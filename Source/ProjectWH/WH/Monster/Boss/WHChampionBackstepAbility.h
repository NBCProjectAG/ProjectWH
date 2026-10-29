#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionBackstepAbility.generated.h"

class AWHMonsterCharacterBase;
class UWHChampionCombatComponent;

// 플레이어가 실제로 만든 장판을 보고 뒤로 뛰는 능력. 공격을 예측해서 피하지 않는다.
// 전투 태스크가 간보기·접근 중에만 검사하므로 공격 연계와 그로기를 끊지 않는다.
// 이동은 백스텝 몽타주의 루트 모션으로 처리. 무적이나 플레이어 입력 변경은 하지 않는다.
UCLASS()
class PROJECTWH_API UWHChampionBackstepAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionBackstepAbility();
    // 0.1초마다 실제 장판을 검사. 반응 지연을 채우면 true. 착지 안전 여부는 따로 판단한다.
    bool PollThreat(AWHMonsterCharacterBase* M, UWHChampionCombatComponent* S);
    // 장판 종료 뒤 남은 이펙트, 몬스터 장판, 다른 층의 장판은 제외한다.
    static bool IsThreatAt(const AActor* Field, const FVector& Location, float Radius, float HalfHeight);
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
    // 백스텝과 장판 대응 돌진이 같은 반응 쿨타임을 공유한다. 실제 발동에 성공했을 때만 호출.
    void ConsumeThreatResponse(UWHChampionCombatComponent* S);
    bool FindSafeDestination(AWHMonsterCharacterBase* M, UWHChampionCombatComponent* S, FVector& Out) const;
private:
    UFUNCTION() void FinishStep();
    UFUNCTION() void CancelStep();
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    double NextScanAt=0., LastPollAt=-100., ThreatSince=-1., NextAllowedAt=0.;
    FVector Destination=FVector::ZeroVector;
    bool bSaved=false, SavedYaw=false, SavedDesired=false, SavedOrient=false;
    float SavedRootScale=1.f;
    uint8 SavedRootMode=0;
};
