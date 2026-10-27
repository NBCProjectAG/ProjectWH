// WHItemUseEffectFragment.h

#pragma once

#include "CoreMinimal.h"
#include "WH/Item/Fragments/WHItemFragment.h"
#include "WH/Item/Types/WHItemEffectSpecStruct.h"
#include "WHItemUseEffectFragment.generated.h"

UCLASS(	BlueprintType,	EditInlineNew,	DefaultToInstanced,	meta = (DisplayName = "Use Effects"))
class PROJECTWH_API UWHItemUseEffectFragment : public UWHItemFragment
{
	GENERATED_BODY()

public:
		// 아이템 사용 성공 시 적용할 효과 목록.
	UPROPERTY(	EditDefaultsOnly,	BlueprintReadOnly,	Category = "WH|Use")
	TArray<FWHItemEffectSpecStruct> Effects;

		// 사용자에게 이 태그 중 하나라도 있으면 사용 거부. 효과 적용·수량 차감 없음.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Use")
	FGameplayTagContainer BlockedOwnerTags;

	// Cosmetic only: follows the successfully applied duration GE, including refresh/removal.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Use|Visual")
	bool bZombieAura = false;
};
