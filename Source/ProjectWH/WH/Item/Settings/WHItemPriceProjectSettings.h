// WHItemPriceProjectSettings.h

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "WHItemPriceProjectSettings.generated.h"

class UWHItemPriceRulesDataAsset;

UCLASS(Config = Game, DefaultConfig,
	meta = (DisplayName = "Item Price"))
class PROJECTWH_API UWHItemPriceProjectSettings
	: public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere,	Category = "WH|Item|Price")
	TSoftObjectPtr<UWHItemPriceRulesDataAsset>
		ItemPriceRules;

	const UWHItemPriceRulesDataAsset* GetItemPriceRules() const;
};