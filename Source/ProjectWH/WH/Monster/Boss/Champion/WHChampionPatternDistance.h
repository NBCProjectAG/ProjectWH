#pragma once
#include "CoreMinimal.h"

namespace WHChampionPatternDistance
{
    // 발 위치가 준비 모션에서 조금 바뀌므로 반경 끝에서 1m 안쪽까지 접근하고 사용.
    // BP 사용 거리를 크게 설정해도 1타가 닿지 않는 먼 거리에서는 선택하지 않음.
    inline float StompStartRange(float ConfiguredDistance, float FirstRadius)
    {
        return FMath::Min(FMath::Max(0.f, ConfiguredDistance), FMath::Max(0.f, FirstRadius - 100.f));
    }
    // 맞히지 못한 채 상대를 1.5m 지나쳤으면 기존 감속 모션으로 종료.
    // 출발 직후에는 판정하지 않고, 적중·붙잡기 상태는 기존 시간과 벽 충돌 분기를 유지.
    inline bool ShouldEndMiss(float Elapsed, float ForwardDistance, bool bHit, bool bCarrying)
    {
        return !bHit && !bCarrying && Elapsed >= .35f && ForwardDistance <= -150.f;
    }
}
