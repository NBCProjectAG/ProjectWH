// WHItemPriceRulesDataAsset.cpp

#include "WHItemPriceRulesDataAsset.h"

float UWHItemPriceRulesDataAsset::GetRarityMultiplier(
	EWHItemRarityType Rarity) const
{
	switch (Rarity)
	{
	case EWHItemRarityType::Common:
		return CommonMultiplier;

	case EWHItemRarityType::Uncommon:
		return UncommonMultiplier;

	case EWHItemRarityType::Rare:
		return RareMultiplier;

	case EWHItemRarityType::Epic:
		return EpicMultiplier;

	case EWHItemRarityType::Legendary:
		return LegendaryMultiplier;

	default:
		return 0.0f;
	}
}

int32 UWHItemPriceRulesDataAsset::CalculateSellPrice(
	const FWHItemDefinitionRowStruct& ItemRow) const
{
	if (ItemRow.PriceMode == EWHItemPriceMode::Direct)
	{
		return FMath::Max(0, ItemRow.SellPrice);
	}

	const FWHItemPriceProfile* Profile =
		PriceProfiles.FindByPredicate(
			[&ItemRow](const FWHItemPriceProfile& Entry)
			{
				return Entry.ProfileId ==
					ItemRow.PriceProfileId;
			});

	if (!Profile || Profile->BaseSellPrice <= 0)
	{
		return 0;
	}

	return FMath::Max(
		0,
		FMath::RoundToInt(
			Profile->BaseSellPrice *
			GetRarityMultiplier(ItemRow.Rarity)));
}