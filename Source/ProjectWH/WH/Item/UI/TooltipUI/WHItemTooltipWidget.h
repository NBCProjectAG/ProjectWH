//WHItemTooltipWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Item/Data/WHItemPriceRulesDataAsset.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"
#include "WHItemTooltipWidget.generated.h"

class UGridInventoryComponent;
class UImage;
class UTextBlock;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHItemTooltipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetItem(
		UGridInventoryComponent* InInventory,
		FGuid InInstanceId);

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RarityText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SellPriceText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuantityText;
};