// WHRelicTypes.h

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WHRelicTypes.generated.h"

UENUM(BlueprintType)
enum class EWHRelicConsumptionPolicy : uint8
{
	Keep UMETA(DisplayName = "발동 후 유지"),

	RemoveAfterActivationLimit
		UMETA(DisplayName = "발동 횟수 소진 시 파괴")
};

/**
 * 같은 효과 DA를 공유하는 유물별 설정.
 * DT_WHRelics의 각 행에서 설정한다.
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRelicDefinitionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	EWHRelicConsumptionPolicy ConsumptionPolicy =
		EWHRelicConsumptionPolicy::Keep;
	
	UPROPERTY(EditAnywhere,	BlueprintReadOnly,	Category = "WH|Relic",	meta = (ClampMin = "1"))
	int32 MaxSuccessfulActivations = 1;

	/**
	 * 같은 효과 구조에서 유물별로 달라지는 수치.
	 * 범위, 피해량, 필요 적중 횟수 등에 사용한다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	TMap<FGameplayTag, float> EffectMagnitudeOverrides;
};