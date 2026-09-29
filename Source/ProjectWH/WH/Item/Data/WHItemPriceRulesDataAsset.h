// WHItemPriceRulesDataAsset.h

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

#include "WHItemPriceRulesDataAsset.generated.h"

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemPriceProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price")
	FName ProfileId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price",
		meta = (ClampMin = "0"))
	int32 BaseSellPrice = 0;
};

UCLASS(BlueprintType)
class PROJECTWH_API UWHItemPriceRulesDataAsset
	: public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price")
	TArray<FWHItemPriceProfile> PriceProfiles;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price|Rarity",
		meta = (ClampMin = "0.0"))
	float CommonMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price|Rarity",
		meta = (ClampMin = "0.0"))
	float UncommonMultiplier = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price|Rarity",
		meta = (ClampMin = "0.0"))
	float RareMultiplier = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price|Rarity",
		meta = (ClampMin = "0.0"))
	float EpicMultiplier = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price|Rarity",
		meta = (ClampMin = "0.0"))
	float LegendaryMultiplier = 16.0f;

	int32 CalculateSellPrice(
		const FWHItemDefinitionRowStruct& ItemRow) const;

private:
	float GetRarityMultiplier(
		EWHItemRarityType Rarity) const;
};