#pragma once
#include "CoreMinimal.h"
#include "WHBansheeHandprintSettings.generated.h"

// 화면 크기에 대한 상대값이다. 해상도가 달라도 같은 비율로 보이게 한다.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHBansheeHandprintStyle
{
    GENERATED_BODY()
    // 1이면 기존 크기, 1.2면 20% 크게 찍힌다. 자국마다 원래의 크기 편차는 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1", ClampMax="3")) float SizeMultiplier=1.f;
    // 손자국만의 진하기 배율이다. 0이면 숨기고 1이면 기존 진하기다. 주변 암전과는 별도다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="3")) float OpacityMultiplier=1.f;
    // 1은 화면 가장자리, 작을수록 중앙에 가까워진다. 중앙과 HUD 보호 영역은 침범하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.35", ClampMax="1.2")) float OuterRadius=1.03f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.35", ClampMax="1.2")) float MiddleRadius=.79f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.35", ClampMax="1.2")) float InnerRadius=.57f;
    FWHBansheeHandprintStyle Clamped() const
    {
        FWHBansheeHandprintStyle R=*this;
        R.SizeMultiplier=FMath::Clamp(SizeMultiplier,.1f,3.f);R.OpacityMultiplier=FMath::Clamp(OpacityMultiplier,0.f,3.f);
        R.OuterRadius=FMath::Clamp(OuterRadius,.35f,1.2f);
        R.MiddleRadius=FMath::Clamp(MiddleRadius,.35f,R.OuterRadius);
        R.InnerRadius=FMath::Clamp(InnerRadius,.35f,R.MiddleRadius);return R;
    }
    bool operator==(const FWHBansheeHandprintStyle& B) const
    {return SizeMultiplier==B.SizeMultiplier&&OpacityMultiplier==B.OpacityMultiplier&&OuterRadius==B.OuterRadius&&MiddleRadius==B.MiddleRadius&&InnerRadius==B.InnerRadius;}
};
