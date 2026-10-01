// WHItemRelicEffectFragment.h

#pragma once

#include "CoreMinimal.h"
#include "../WHItemFragment.h"
#include "WH/Item/Types/WHItemEffectSpecStruct.h"
#include "WHItemRelicEffectFragment.generated.h"

	// 모든 유물 효과 Fragment의 공통 부모.
	// 효과 구성 : DA에 두고 -> 등급·발동 횟수·유물별 수치는 DT 행에서 설정.
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class PROJECTWH_API UWHItemRelicEffectFragment
	: public UWHItemFragment
{
	GENERATED_BODY()

public:
		// 유물을 보유하는 동안 소유자에게 적용할 Infinite GE.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Item|Relic")
	TArray<FWHItemEffectSpecStruct> WhileOwnedEffects;

		// 유물 발동 조건이 성공했을 때 적용할 GE.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Item|Relic")
	TArray<FWHItemEffectSpecStruct> ActivationEffects;
};