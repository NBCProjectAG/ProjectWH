//WHItemRelicSlotUnlockFragment.h

#pragma once

#include "CoreMinimal.h"
#include "WHItemRelicEffectFragment.h"
#include "WHItemRelicSlotUnlockFragment.generated.h"

// 해금용 아이템을 유물로 인식시키는 Fragment.
// 실제 해금 대상은 DT의 RelicSettings에서 설정합니다.
UCLASS(
	BlueprintType,
	EditInlineNew,
	DefaultToInstanced,
	meta = (DisplayName = "Relic - Bonus Slot Unlock"))
class PROJECTWH_API UWHItemRelicSlotUnlockFragment
	: public UWHItemRelicEffectFragment
{
	GENERATED_BODY()
};