#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHChampionPushComponent.generated.h"

class ACharacter;
class UAnimInstance;

// 발차기에 맞은 대상이 도착할 위치와 시간을 서버에서 정해서 전달
// 거리는 보스 중심부터 ApproachMinDistance까지. 벽이 있으면 실제 충돌 위치에서 멈춤
USTRUCT()
struct FWHChampionPushState
{
    GENERATED_BODY()
    UPROPERTY() bool bActive = false;
    UPROPERTY() FVector Goal = FVector::ZeroVector;
    UPROPERTY() float StartedAt = 0.f;
    UPROPERTY() float Duration = 0.f;
};

// 플레이어 소스는 바꾸지 않고, 적중한 대상에 잠시 붙여서 밀어내기를 관리
// 피격 애니메이션의 이동이 밀어내기를 덮지 않도록 이동 추출만 잠시 무시하고 끝나면 복구
// 입력·이동 모드·충돌 설정은 변경하지 않음. 실제 이동과 벽 충돌은 CharacterMovement가 처리
UCLASS()
class PROJECTWH_API UWHChampionPushComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHChampionPushComponent();
    bool IsPushing() const { return PushState.bActive; }
    static void PushToLocation(ACharacter* Victim, FVector Goal, float Duration);
    static void PushToChargeRange(ACharacter* Victim, ACharacter* Boss, float MinDistance, float Speed);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_PushState) FWHChampionPushState PushState;
    UFUNCTION() void OnRep_PushState();
    void ClearLocalPush();
    void StopPush();
    float ServerTime() const;
    TWeakObjectPtr<UAnimInstance> SavedAnim;
    uint8 SavedRootMotionMode = 0;
    uint16 MotionId = 0;
    bool bApplied = false;
};
