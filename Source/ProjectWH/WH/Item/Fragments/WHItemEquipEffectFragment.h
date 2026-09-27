//WHItemEquipEffectFragment.h

#pragma once

#include "CoreMinimal.h"
#include "WHItemFragment.h"
#include "WH/Item/Types/WHItemEffectSpecStruct.h"
#include "WHItemEquipEffectFragment.generated.h"

UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class PROJECTWH_API UWHItemEquipEffectFragment : public UWHItemFragment
{
	GENERATED_BODY()

public:
	// 장착 중 적용할 GameplayEffect 목록
	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Equip")
	TArray<FWHItemEffectSpecStruct> Effects;
};