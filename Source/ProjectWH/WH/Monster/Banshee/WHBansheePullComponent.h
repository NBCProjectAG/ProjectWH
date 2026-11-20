#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHBansheePullComponent.generated.h"
class ACharacter;
class AWHBansheeBlackOrb;
class AWHBansheeCursedRain;

USTRUCT()
struct FWHRainHand
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<AWHBansheeCursedRain> Rain;
    UPROPERTY() FVector_NetQuantize10 Anchor;
    UPROPERTY() double PullStartsAt = 0.;
};

// 밴시가 흡입할 때만 대상에게 붙인다. 플레이어 클래스나 애니메이션 설정은 바꾸지 않는다.
// 이동 완료 알림에서 적용해서 정지/공격 루트모션이 흡입을 덮어쓰지 않게 한다.
UCLASS()
class PROJECTWH_API UWHBansheePullComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHBansheePullComponent();
    static void RegisterHand(ACharacter* Victim, AWHBansheeCursedRain* Rain, double PullStartsAt);
    static void ReleaseHand(ACharacter* Victim, AWHBansheeCursedRain* Rain);
    static const FWHRainHand* FindHand(ACharacter* Victim, const AWHBansheeCursedRain* Rain);
    static void AddSource(ACharacter* Victim, AWHBansheeBlackOrb* Orb);
    static void RemoveSource(ACharacter* Victim, AWHBansheeBlackOrb* Orb);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    // 서버에서 등록한 구체를 소유 클라이언트에도 전달한다. 여러 밴시의 흡입도 중복 등록하지 않는다.
    UPROPERTY(Replicated) TArray<TObjectPtr<AWHBansheeBlackOrb>> Sources;
    UPROPERTY(Replicated) TArray<FWHRainHand> RainHands;
    UFUNCTION() void AfterMovement(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
};
