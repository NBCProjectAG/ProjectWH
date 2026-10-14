#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffect.h"
#include "WHGoblinCloudBuffComponent.generated.h"

class AWHMonsterCharacterBase;
struct FOnAttributeChangeData;

// 공용 전투 코드를 변경하지 않고 고블린의 이동/공격 속성만 강화한다.
UCLASS()
class PROJECTWH_API UWHGoblinCloudHasteEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UWHGoblinCloudHasteEffect();
};

// 구름 버프 수명과 이동/공격 애니메이션 배율을 함께 관리한다.
UCLASS(ClassGroup=(Monster))
class PROJECTWH_API UWHGoblinCloudBuffComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHGoblinCloudBuffComponent();
    // 살아 있는 고블린 종족만 대상. 플레이어나 다른 몬스터는 제외한다.
    static bool IsEligible(const AWHMonsterCharacterBase* Monster);
    // 기존 컴포넌트를 재사용하여 여러 구름에 닿아도 배율이 누적되지 않는다.
    static UWHGoblinCloudBuffComponent* Apply(AWHMonsterCharacterBase* Monster, float Duration);
    // 서버에서 지속 시간만 갱신한다.
    void Refresh(float Duration);
    // 이 컴포넌트의 효과만 제거하고 다른 속도 효과는 보존한다.
    void RemoveBuff();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    friend class FWHShamanRainGameplayTest;
    UPROPERTY(ReplicatedUsing=OnRep_Active)
    bool bActive = false;
    UFUNCTION() void OnRep_Active();
    void UpdateAnimation();
    void OnMoveSpeedChanged(const FOnAttributeChangeData& Data);
    FActiveGameplayEffectHandle EffectHandle;
    FDelegateHandle MoveSpeedHandle;
    double ExpiresAt = 0.;
    // 몬스터가 별도로 지정한 이동 속도와 GAS 속성 사이의 비율을 보존한다.
    float MovementToAttributeRatio = 1.f;
    // 매 프레임 이전 배율을 제거한 뒤 새 배율을 적용하여 누적 곱셈을 방지한다.
    float AppliedAnimationMultiplier = 1.f;
};
