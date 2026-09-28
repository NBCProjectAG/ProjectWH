// WHItemRelicDeathPreventionFragment.h

#pragma once

#include "CoreMinimal.h"
#include "WHItemRelicEffectFragment.h"
#include "WHItemRelicDeathPreventionFragment.generated.h"

/* 사망을 실제로 방지했을 때 한 번 발동한 것으로 처리하는 유물. */
UCLASS(	BlueprintType,	EditInlineNew,	DefaultToInstanced,	meta = (DisplayName = "Relic - Death Prevention"))
class PROJECTWH_API UWHItemRelicDeathPreventionFragment
	: public UWHItemRelicEffectFragment
{
	GENERATED_BODY()
};