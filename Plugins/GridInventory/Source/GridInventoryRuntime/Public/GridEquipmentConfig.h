#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GridInventoryTypes.h"
#include "GridEquipmentConfig.generated.h"

/** Shared authoring asset: server validates these parts and the equipment Designer previews them. */
UCLASS(BlueprintType)
class GRIDINVENTORYRUNTIME_API UGridEquipmentConfig : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(ShowOnlyInnerProperties))
    FGridEquipmentParts EnabledParts;
};
