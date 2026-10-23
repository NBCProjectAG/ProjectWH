#include "WHChampionChargeRootMotion.h"

float FWHChampionChargeRootMotion::SpeedMultiplierAt(float Elapsed, float RampTime, float PeakMultiplier)
{
    const float Alpha = RampTime > KINDA_SMALL_NUMBER ? FMath::Clamp(Elapsed / RampTime, 0.f, 1.f) : 1.f;
    return FMath::Lerp(1.f, FMath::Max(1.f, PeakMultiplier), Alpha);
}

FRootMotionSource* FWHChampionChargeRootMotion::Clone() const
{
    return new FWHChampionChargeRootMotion(*this);
}

UScriptStruct* FWHChampionChargeRootMotion::GetScriptStruct() const
{
    return StaticStruct();
}

bool FWHChampionChargeRootMotion::Matches(const FRootMotionSource* Other) const
{
    if (!FRootMotionSource_ConstantForce::Matches(Other)) return false;
    const auto* Charge = static_cast<const FWHChampionChargeRootMotion*>(Other);
    return AccelerationTime == Charge->AccelerationTime && MaxSpeedMultiplier == Charge->MaxSpeedMultiplier;
}

bool FWHChampionChargeRootMotion::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
    const bool bResult = FRootMotionSource_ConstantForce::NetSerialize(Ar, Map, bOutSuccess);
    Ar << AccelerationTime;
    Ar << MaxSpeedMultiplier;
    bOutSuccess = bOutSuccess && !Ar.IsError();
    return bResult;
}

void FWHChampionChargeRootMotion::PrepareRootMotion(float SimulationTime, float MovementTickTime,
    const ACharacter& Character, const UCharacterMovementComponent& MoveComponent)
{
    // 원래 Force는 출발 속도로 유지. 매 이동 틱에서 경과 시간에 따른 배율만 잠시 적용
    // 복제 비교에 쓰이는 설정값이 매 프레임 달라지는 것을 방지
    const FVector StartForce = Force;
    Force *= SpeedMultiplierAt(GetTime() + SimulationTime * .5f, AccelerationTime, MaxSpeedMultiplier);
    FRootMotionSource_ConstantForce::PrepareRootMotion(SimulationTime, MovementTickTime, Character, MoveComponent);
    Force = StartForce;
}
