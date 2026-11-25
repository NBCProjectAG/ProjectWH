#pragma once

#include "Animation/AnimInstance.h"
#include "WHLichWalkAnimInstance.generated.h"

class UAnimSequence;
struct FWHLichWalkProxy;

/** Phase-one staff locomotion. Samples the distance actually travelled by the mesh. */
UCLASS(Transient)
class PROJECTWH_API UWHLichWalkAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UWHLichWalkAnimInstance();
    UFUNCTION(BlueprintPure, Category="Lich|Movement")
    float GetStridePhase() const;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
private:
    friend struct FWHLichWalkProxy;
    UPROPERTY() TObjectPtr<UAnimSequence> Idle;
    // Forward, backward, left, right. Each cycle begins on left-foot support.
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Walks;
};
