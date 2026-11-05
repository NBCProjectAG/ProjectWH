#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHZombieRestPoseComponent.generated.h"

class UAnimSequence;
class UAnimMontage;

// 적을 발견하기 전에는 숙여서 쉬고, 적을 발견하면 원래 이동 그래프의 전투 자세를 사용한다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHZombieRestPoseComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHZombieRestPoseComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    // 서 있을 때만 덮어쓸 비전투 자세. 이동과 공격은 기존 애니메이션에서 처리한다.
    UPROPERTY(EditDefaultsOnly, Category="Monster|Idle")
    TObjectPtr<UAnimSequence> RestPose;

    // 한 번 발견하면 대상을 놓쳐도 숙이지 않는다. 늦게 접속한 클라이언트에도 첫 발견 여부를 전달한다.
    UPROPERTY(Replicated)
    bool bHasSpottedPlayer = false;

    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> RestMontage;
};
