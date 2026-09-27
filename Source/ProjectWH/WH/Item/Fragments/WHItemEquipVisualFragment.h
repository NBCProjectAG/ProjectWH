//WHItemEquipVisualFragment.h

#pragma once

#include "CoreMinimal.h"
#include "WHItemFragment.h"
#include "WHItemEquipVisualFragment.generated.h"

class UStaticMesh;

UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class PROJECTWH_API UWHItemEquipVisualFragment : public UWHItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Visual")
	TSoftObjectPtr<UStaticMesh> EquippedMesh;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Visual")
	FName AttachSocket = TEXT("WeaponSocket");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Visual")
	FTransform RelativeTransform;
};