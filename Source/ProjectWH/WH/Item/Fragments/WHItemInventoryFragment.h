//WHItemInventoryFragment.h
	//Item을 인벤토리에 넣을 시의 규칙 Fragment.

#pragma once

#include "CoreMinimal.h"
#include "WHItemFragment.h"
#include "WHItemInventoryFragment.generated.h"

UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, meta = (DisplayName = "Inventory Rules"))
class PROJECTWH_API UWHItemInventoryFragment : public UWHItemFragment
{
	GENERATED_BODY()

public:
		// 아이템이 차지하는 가로·세로 칸 수.
	UPROPERTY(EditDefaultsOnly,	BlueprintReadOnly,	Category = "WH|Inventory",	meta = (ClampMin = "1"))
	FIntPoint GridSize = FIntPoint(1, 1);

		// 한 스택에 들어가는 최대 수량.
	UPROPERTY(EditDefaultsOnly,	BlueprintReadOnly,	Category = "WH|Inventory",	meta = (ClampMin = "1"))
	int32 MaxStackSize = 1;

		// 인벤토리에서 아이템 회전을 허용할지 결정.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Inventory")
	bool bCanRotate = true;
};