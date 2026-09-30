#pragma once

#include "CoreMinimal.h"
#include "WHItemCategoryType.generated.h"

/** 아이템 종류. 통계(획득/구매/판매 수)와 도감 탭 분류용 (RECORDS.md §6.1). 표(DT_WHRelics 등)에 맞게 채운다. */
UENUM(BlueprintType)
enum class EWHItemCategoryType : uint8
{
	None,
	Relic,
	Equipment,
	Consumable
};
