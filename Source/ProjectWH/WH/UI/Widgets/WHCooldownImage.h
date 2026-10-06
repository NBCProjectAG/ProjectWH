#pragma once

#include "CoreMinimal.h"
#include "Components/Image.h"
#include "WHCooldownImage.generated.h"

/**
 * 쿨타임 원형 마스크. 브러시 머티리얼(M_WHUI_RadialCooldown)의 "Percent" 값을 Percent 프로퍼티로 노출해서
 * MVVM에서 뷰모델 값을 바로 바인딩할 수 있게 한다.
 */
UCLASS()
class PROJECTWH_API UWHCooldownImage : public UImage
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintSetter)
	void SetPercent(float InPercent);

	float GetPercent() const { return Percent; }

protected:
	virtual void SynchronizeProperties() override;

	/** 0~1. 덮인(아직 남은) 비율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetPercent, Category = "WH|UI", meta = (ClampMin = "0", ClampMax = "1"))
	float Percent = 0.f;

private:
	void ApplyPercent();
};
