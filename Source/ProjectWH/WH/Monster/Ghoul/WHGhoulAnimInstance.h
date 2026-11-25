#pragma once

#include "WH/Monster/Boss/Champion/WHChampionAnimInstance.h"
#include "WHGhoulAnimInstance.generated.h"

class UAnimMontage;

// 지상 이동은 속도와 방향으로 섞고, 공중에 있을 때만 점프·낙하·착지 모션을 덮어쓴다.
UCLASS()
class PROJECTWH_API UWHGhoulAnimInstance : public UWHChampionAnimInstance
{
    GENERATED_BODY()
protected:
    virtual void NativeInitializeAnimation() override;
    virtual void NativeUpdateAnimation(float DeltaSeconds) override;

    UPROPERTY(EditDefaultsOnly, Category="Monster|Movement")
    TObjectPtr<UAnimMontage> JumpMontage;

    UPROPERTY(EditDefaultsOnly, Category="Monster|Movement")
    TObjectPtr<UAnimMontage> FallLoopMontage;

    UPROPERTY(EditDefaultsOnly, Category="Monster|Movement")
    TObjectPtr<UAnimMontage> LandMontage;

private:
    bool bWasFalling = false;
    bool bPlayingFallLoop = false;
};
