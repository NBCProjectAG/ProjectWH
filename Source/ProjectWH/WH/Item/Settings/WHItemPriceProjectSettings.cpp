//WHItemPriceProjectSettings.cpp

#include "WHItemPriceProjectSettings.h"

#include "WH/Item/Data/WHItemPriceRulesDataAsset.h"

const UWHItemPriceRulesDataAsset*
UWHItemPriceProjectSettings::GetItemPriceRules() const
{
	if (const UWHItemPriceRulesDataAsset* LoadedRules =	ItemPriceRules.Get())
	{
		return LoadedRules;
	}

	return ItemPriceRules.IsNull()	? nullptr	: ItemPriceRules.LoadSynchronous();
}