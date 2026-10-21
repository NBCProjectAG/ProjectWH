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

    // 캐릭터가 바라보는 방향 기준. 앞 0도, 오른쪽 90도, 뒤 ±180도
    UPROPERTY(BlueprintReadOnly, Transient, Category="Movement")
    float MovementDirection = 0.f;
};
