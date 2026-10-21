#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "WHChampionAnimInstance.generated.h"

// 챔피언의 실제 이동 방향을 애니메이션에 전달
// 완성한 걷기 모션은 그대로 두고, 블렌드스페이스에서 앞·뒤·좌·우를 골라 재생
UCLASS()
class PROJECTWH_API UWHChampionAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    // 캐릭터가 바라보는 방향을 기준으로 한 이동 각도
    // 앞 0도, 오른쪽 90도, 왼쪽 -90도, 뒤 ±180도. 멈추면 마지막 방향 유지
    // ABP의 이동 블렌드스페이스 Direction 입력에 연결
    UPROPERTY(BlueprintReadOnly, Transient, Category="Monster|Animation")
    float MovementDirection = 0.f;

    virtual void NativeUpdateAnimation(float DeltaSeconds) override;
};
