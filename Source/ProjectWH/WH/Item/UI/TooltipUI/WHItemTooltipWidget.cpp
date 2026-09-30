//WHItemTooltipWidget.cpp

#include "WHItemTooltipWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GameFramework/Actor.h"


#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"

#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"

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

void UWHItemTooltipWidget::SetItem(	UGridInventoryComponent* InInventory,FGuid InInstanceId)
{
	UnbindStatSources();

	ObservedInventory = InInventory;
	ObservedInstanceId = InInstanceId;

	BindStatSources();
	RefreshStatText();
	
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

void UWHItemTooltipWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 툴팁의 Slate 위젯이 다시 만들어지는 경우에도 연결합니다.
	BindStatSources();
	RefreshStatText();
}

void UWHItemTooltipWidget::NativeDestruct()
{
	UnbindStatSources();
	Super::NativeDestruct();
}

void UWHItemTooltipWidget::BindStatSources()
{
	if (!IsValid(ObservedInventory))
	{
		return;
	}

	ObservedInventory->OnInventoryChanged.AddUniqueDynamic(
		this,
		&ThisClass::RefreshStatText);

	AActor* InventoryOwner = ObservedInventory->GetOwner();

	UWHItemInstanceStatsComponent* NewStats = IsValid(InventoryOwner)
		? InventoryOwner->FindComponentByClass<UWHItemInstanceStatsComponent>()
		: nullptr;

	if (ObservedStats != NewStats)
	{
		if (IsValid(ObservedStats))
		{
			ObservedStats->OnItemStatsChanged.RemoveDynamic(
				this,
				&ThisClass::RefreshStatText);
		}

		ObservedStats = NewStats;
	}

	if (IsValid(ObservedStats))
	{
		ObservedStats->OnItemStatsChanged.AddUniqueDynamic(
			this,
			&ThisClass::RefreshStatText);
	}
}

void UWHItemTooltipWidget::UnbindStatSources()
{
	if (IsValid(ObservedInventory))
	{
		ObservedInventory->OnInventoryChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshStatText);
	}

	if (IsValid(ObservedStats))
	{
		ObservedStats->OnItemStatsChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshStatText);
	}

	ObservedStats = nullptr;
}

void UWHItemTooltipWidget::RefreshStatText()
{
	if (!StatsText)
	{
		return;
	}

	StatsText->SetText(FText::GetEmpty());
	StatsText->SetVisibility(ESlateVisibility::Collapsed);

	if (!IsValid(ObservedInventory)
		|| !ObservedInstanceId.IsValid()
		|| !ObservedInventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!ObservedInventory->GetSlot(ObservedInstanceId, InventorySlot)
		|| !IsValid(InventorySlot.Item.Get()))
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		ObservedInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				InventorySlot.Item->GetDefinitionId(),
				TEXT("TooltipStats"));

	if (!ItemRow
		|| ItemRow->EquipmentType == EGridEquipmentSlot::None
		|| ItemRow->EquipmentStats.IsEmpty())
	{
		return;
	}

	// 옵션 컴포넌트가 나중에 확인되는 경우에도 연결을 재확인합니다.
	BindStatSources();

	if (!IsValid(ObservedStats))
	{
		StatsText->SetText(
			NSLOCTEXT("WHItemTooltip", "StatsUnavailable", "옵션 정보 미확인"));
		StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	const TArray<FWHItemStatDisplayStruct> DisplayStats =
		ObservedStats->GetStatDisplay(ObservedInstanceId);

	if (DisplayStats.IsEmpty())
	{
		StatsText->SetText(
			NSLOCTEXT("WHItemTooltip", "StatsUnavailable", "옵션 정보 미확인"));
		StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	TArray<FText> Lines;
	Lines.Reserve(DisplayStats.Num());

	for (const FWHItemStatDisplayStruct& Display : DisplayStats)
	{
		Lines.Add(Display.Text);
	}

	// 이미 완성된 각 옵션 문구를 줄바꿈으로 배치하기만 합니다.
	StatsText->SetText(FText::Join(FText::FromString(TEXT("\n")), Lines));
	StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
}