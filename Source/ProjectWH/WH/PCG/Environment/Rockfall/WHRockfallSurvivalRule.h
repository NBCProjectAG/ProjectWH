#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/WHRoomClearRule.h"
#include "WHRockfallSurvivalRule.generated.h"

// 낙석 방 전용이다. 다른 방의 공통 클리어 규칙은 변경하지 않는다.
UCLASS(DisplayName = "Rockfall Survival")
class PROJECTWH_API UWHRockfallSurvivalRule : public UWHRoomClearRule
{
	GENERATED_BODY()

public:
	virtual void BeginRule_Implementation() override;
	virtual void EndRule_Implementation() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "1.0"))
	float SurvivalDuration = 30.f;

private:
	void CheckSurvival();
	FTimerHandle SurvivalTimerHandle;
	double SurvivalEndsAt = 0.0;
};
