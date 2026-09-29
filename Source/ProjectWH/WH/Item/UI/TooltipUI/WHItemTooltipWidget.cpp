//WHItemTooltipWidget.cpp

#include "WHItemTooltipWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"

#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"

namespace WHItemTooltip
{
	FText GetRarityText(EWHItemRarityType Rarity)
	{
		switch (Rarity)
		{
		case EWHItemRarityType::Common:
			return FText::FromString(TEXT("일반"));

		case EWHItemRarityType::Uncommon:
			return FText::FromString(TEXT("고급"));

		case EWHItemRarityType::Rare:
			return FText::FromString(TEXT("희귀"));

		case EWHItemRarityType::Epic:
			return FText::FromString(TEXT("영웅"));

		case EWHItemRarityType::Legendary:
			return FText::FromString(TEXT("전설"));

		default:
			return FText::GetEmpty();
		}
	}
}

void UWHItemTooltipWidget::SetItem(
	UGridInventoryComponent* InInventory,
	FGuid InInstanceId)
{
	if (!InInventory || !InInventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!InInventory->GetSlot(InInstanceId, InventorySlot)
		|| !InventorySlot.Item)
	{
		return;
	}

	const FName DefinitionId = InventorySlot.Item->GetDefinitionId();

	const FWHItemDefinitionRowStruct* ItemRow =
		InInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				DefinitionId,
				TEXT("ItemTooltip"));

	if (!ItemRow)
	{
		return;
	}

	FGridItemDefinition Definition;

	const bool bResolved =
		InInventory->ResolveDefinition(
			DefinitionId,
			Definition);

	if (ItemIcon)
	{
		UTexture2D* IconTexture =
			bResolved
			? Definition.Icon.LoadSynchronous()
			: nullptr;

		ItemIcon->SetBrushFromTexture(
			IconTexture,
			true);

		ItemIcon->SetVisibility(IconTexture	? ESlateVisibility::HitTestInvisible: ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(bResolved	? Definition.DisplayName	: FText::FromName(DefinitionId));
	}

	if (RarityText)
	{
		RarityText->SetText(WHItemTooltip::GetRarityText(ItemRow->Rarity));
	}

	if (DescriptionText)
	{
		DescriptionText->SetText(ItemRow->Description);
	}

	if (SellPriceText)
	{
		const UWHItemPriceProjectSettings* PriceSettings =	GetDefault<UWHItemPriceProjectSettings>();

		const UWHItemPriceRulesDataAsset* PriceRules =	PriceSettings ? PriceSettings->GetItemPriceRules()	: nullptr;

		const int32 CalculatedSellPrice = PriceRules ? PriceRules->CalculateSellPrice(*ItemRow)	: 0;

		SellPriceText->SetText(
			CalculatedSellPrice > 0
			? FText::Format(
				FText::FromString(TEXT("판매가: {0}")),
				FText::AsNumber(CalculatedSellPrice))
			: FText::FromString(TEXT("판매 불가")));
	}

	if (QuantityText)
	{
		QuantityText->SetText( FText::Format(FText::FromString( TEXT("보유 수량: {0}")), FText::AsNumber(InventorySlot.Item->GetQuantity())));
	}
}