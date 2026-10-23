#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHChampionCarryComponent.generated.h"

class ACharacter;
class UAbilitySystemComponent;

// 플레이어 코드를 수정하지 않고 보스가 붙잡기 상태를 관리
// 서버에서 대상과 원래 이동 모드를 전달. 대상 클라이언트에서도 점프·이동 예측을 잠시 중지
USTRUCT()
struct FWHChampionCarryState
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<ACharacter> Victim;
    UPROPERTY() uint8 MovementMode = 1;
    UPROPERTY() uint8 CustomMode = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHChampionCarryBlocked, const FHitResult&, Hit);

UCLASS()
class PROJECTWH_API UWHChampionCarryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHChampionCarryComponent();
    // 이미 잡힌 대상·사망·무적은 제외. 한 번에 한 명만 앞에 붙잡음
    bool BeginCarry(ACharacter* Victim);
    void ReleaseCarry();
    ACharacter* GetCarriedCharacter() const { return CarryState.Victim; }
    // 해제 전에 충돌 정보를 전달해서 붙잡힌 대상에게 벽 충돌 피해를 처리할 수 있게 함
    // 사망·대상 소실은 빈 Hit를 전달. 충돌 피해와 구분
    FWHChampionCarryBlocked OnCarryBlocked;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_CarryState) FWHChampionCarryState CarryState;
    UFUNCTION() void OnRep_CarryState();
    void ApplyLocalRestriction();
    void RemoveLocalRestriction();
    bool MoveVictim(FHitResult& Hit);
    TWeakObjectPtr<ACharacter> RestrictedVictim;
    TWeakObjectPtr<UAbilitySystemComponent> RestrictedASC;
    uint8 SavedMovementMode = 1;
    uint8 SavedCustomMode = 0;
    bool bSavedControllerYaw = false;
    bool bAddedHitReact = false;
    bool bBossIgnoredVictim = false;
    bool bVictimIgnoredBoss = false;
    float CarryDistance = 0.f;
    float CarryHeightOffset = 0.f;
};
