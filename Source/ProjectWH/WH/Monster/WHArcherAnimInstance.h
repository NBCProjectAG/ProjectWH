#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "WHArcherAnimInstance.generated.h"

UCLASS()
class PROJECTWH_API UWHArcherAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    virtual void NativeUpdateAnimation(float DeltaSeconds) override;

    // Direction relative to the facing actor: forward 0, right 90, back +/-180.
    UPROPERTY(BlueprintReadOnly, Transient, Category="Movement")
    float MovementDirection = 0.f;
};
