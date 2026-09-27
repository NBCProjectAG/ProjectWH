// WHItemEffectSpecStruct.h

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "WHItemEffectSpecStruct.generated.h"

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemEffectSpecStruct
{
	GENERATED_BODY()

		// 적용할 GameplayEffect.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Effect")
	TSoftClassPtr<UGameplayEffect> GameplayEffect;

		// GameplayEffect를 적용할 레벨.
	UPROPERTY(EditDefaultsOnly,	BlueprintReadOnly,	Category = "WH|Effect",	meta = (ClampMin = "1.0"))
	float EffectLevel = 1.0f;
	
		// GE를 적용할 때 전달할 태그별 수치.
		// 예: Data.Heal.Amount -> 30
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Effect")
	TMap<FGameplayTag, float> SetByCallerMagnitudes;
};