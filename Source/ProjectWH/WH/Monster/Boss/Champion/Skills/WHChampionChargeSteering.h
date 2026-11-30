#pragma once
#include "CoreMinimal.h"

// 이동과 판정은 기존 돌진이 담당하고 여기서는 바라볼 방향만 계산
namespace WHChampionChargeSteering
{
    inline float UpdateYaw(bool& bLocked, float Yaw, const FVector& ToTarget, float Gap, float Speed,
        float AccelerationAlpha, float InitialTurnSpeed, float FinalTurnSpeed, float LockTime, float Dt, bool bCarrying)
    {
        const FVector Direction = ToTarget.GetSafeNormal2D();
        const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
        // 옆을 지나간 상대에게 되돌아 꺾지 않음. 붙잡은 상대를 따라 도는 현상도 방지
        bLocked |= bCarrying || Direction.IsNearlyZero() || FVector::DotProduct(Forward, Direction) <= 0.f
            || (LockTime > 0.f && Gap <= FMath::Max(0.f, Speed) * LockTime);
        if (bLocked) return Yaw;
        const float TurnSpeed = FMath::Lerp(FMath::Max(0.f, InitialTurnSpeed), FMath::Max(0.f, FinalTurnSpeed),
            FMath::Clamp(AccelerationAlpha, 0.f, 1.f));
        return FMath::FixedTurn(Yaw, Direction.Rotation().Yaw, TurnSpeed * FMath::Max(0.f, Dt));
    }
}
