#pragma once

#include "CoreMinimal.h"
#include "GameFramework/RootMotionSource.h"
#include "WHChampionChargeRootMotion.generated.h"

// 돌진 가속을 캐릭터 이동에 적용. 로컬 전방을 사용해서 몸이 회전하면 이동 방향도 함께 바뀜
// 시간과 가속 설정을 복제하므로 클라이언트도 같은 가속으로 이동을 계산
USTRUCT()
struct PROJECTWH_API FWHChampionChargeRootMotion : public FRootMotionSource_ConstantForce
{
    GENERATED_BODY()

    UPROPERTY() float AccelerationTime = 1.f;
    UPROPERTY() float MaxSpeedMultiplier = 2.f;

    static float SpeedMultiplierAt(float Elapsed, float RampTime, float PeakMultiplier);
    virtual FRootMotionSource* Clone() const override;
    virtual UScriptStruct* GetScriptStruct() const override;
    virtual bool Matches(const FRootMotionSource* Other) const override;
    virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
    virtual void PrepareRootMotion(float SimulationTime, float MovementTickTime,
        const ACharacter& Character, const UCharacterMovementComponent& MoveComponent) override;
};

template<>
struct TStructOpsTypeTraits<FWHChampionChargeRootMotion> : public TStructOpsTypeTraitsBase2<FWHChampionChargeRootMotion>
{
    enum { WithNetSerializer = true, WithCopy = true };
};
