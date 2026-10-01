//WHItemTooltipWidget.cpp

#include "WHItemTooltipWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GameFramework/Actor.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"

#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"
#include "WH/Item/Types/WHItemRarityStyle.h"
#include "WH/Item/Components/WHRelicComponent.h"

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
			? FText::Format(FText::FromString(TEXT("판매가: {0}")), FText::AsNumber(CalculatedSellPrice))
			: FText::FromString(TEXT("판매 불가")));
	}

	if (QuantityText)
	{
		QuantityText->SetText( FText::Format(FText::FromString( TEXT("보유 수량: {0}")), FText::AsNumber(InventorySlot.Item->GetQuantity())));
	}

	RefreshStatText();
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

	if (!ItemRow)
	{
		return;
	}

		// 소비 아이템과 옵션 없는 장비도 기본 희귀도 이름색을 사용.
		// 옵션 정보가 준비되지 않은 경우에도 이 색이 유지됨.
	if (ItemNameText)
	{
		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetBaseColor(ItemRow->Rarity)));
	}

	if (ItemRow->EquipmentType == EGridEquipmentSlot::None
		|| ItemRow->EquipmentStats.IsEmpty())
	{
		return;
	}

		// 옵션 컴포넌트가 나중에 확인되는 경우에도 연결을 재확인.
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

	// 이름색은 모든 옵션이 준비됐을 때만 변경합니다.
	int64 TotalBonus = 0;
	bool bAllStatsReady = true;

	for (const FWHItemStatDisplayStruct& Display : DisplayStats)
	{
		if (!Display.bReady)
		{
			bAllStatsReady = false;
			break;
		}

		TotalBonus += static_cast<int64>(Display.Bonus);
	}

	if (ItemNameText)
	{
		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetNameColor(
					ItemRow->Rarity,
					bAllStatsReady ? TotalBonus : 0)));
	}

	// 표시 이름에 특수문자가 있어도 RichText 태그로 해석되지 않도록 합니다.
	const auto EscapeRichText = [](const FString& Text) -> FString
	{
		FString Escaped = Text;
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Escaped.ReplaceInline(TEXT("\""), TEXT("&quot;"));
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return Escaped;
	};

	TArray<FText> Lines;
	Lines.Reserve(DisplayStats.Num());

	for (const FWHItemStatDisplayStruct& Display : DisplayStats)
	{
		// 추가값 0과 미확인 문구는 기본 글자색으로 표시합니다.
		if (!Display.bReady || Display.Bonus == 0)
		{
			Lines.Add(
				FText::FromString(
					EscapeRichText(Display.Text.ToString())));
			continue;
		}

		const FText SafeDisplayName = FText::FromString(
			EscapeRichText(Display.DisplayName.ToString()));

		const FText Format = Display.Bonus > 0
			? NSLOCTEXT(
				"WHItemTooltip",
				"PositiveBonusRichText",
				"{0} {1}(<StatBonusPositive>+{2}</>)")
			: NSLOCTEXT(
				"WHItemTooltip",
				"NegativeBonusRichText",
				"{0} {1}(<StatBonusNegative>{2}</>)");

		Lines.Add(
			FText::Format(
				Format,
				SafeDisplayName,
				FText::AsNumber(Display.BaseValue),
				FText::AsNumber(Display.Bonus)));
	}

	StatsText->SetText(
		FText::Join(
			FText::FromString(TEXT("\n")),
			Lines));

	StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UWHItemTooltipWidget::SetRelic(
	UGridInventoryComponent* InInventory,
	const FWHRelicEntry& InEntry,
	bool bInEquipped)
{
	UnbindStatSources();

	ObservedInventory = nullptr;
	ObservedInstanceId = FGuid();

	if (StatsText)
	{
		StatsText->SetText(FText::GetEmpty());
		StatsText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!IsValid(InInventory)
		|| !InInventory->ItemDefinitions
		|| InEntry.DefinitionId.IsNone())
	{
		return false;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		InInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				InEntry.DefinitionId,
				TEXT("RelicTooltip"),
				false);

	if (!ItemRow)
	{
		return false;
	}

	FGridItemDefinition Definition;

	const bool bResolved = InInventory->ResolveDefinition(
		InEntry.DefinitionId,
		Definition);

	if (ItemIcon)
	{
		UTexture2D* IconTexture = bResolved
			? Definition.Icon.LoadSynchronous()
			: nullptr;

		ItemIcon->SetBrushFromTexture(IconTexture);

		ItemIcon->SetVisibility(
			IconTexture
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(
			bResolved
			? Definition.DisplayName
			: FText::FromName(InEntry.DefinitionId));

		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetBaseColor(ItemRow->Rarity)));
	}

	if (RarityText)
	{
		RarityText->SetText(
			WHItemTooltip::GetRarityText(ItemRow->Rarity));
	}

	if (DescriptionText)
	{
		DescriptionText->SetText(ItemRow->Description);
	}

	if (SellPriceText)
	{
		const UWHItemPriceProjectSettings* PriceSettings =
			GetDefault<UWHItemPriceProjectSettings>();

		const UWHItemPriceRulesDataAsset* PriceRules =
			PriceSettings
			? PriceSettings->GetItemPriceRules()
			: nullptr;

		const int32 Price = PriceRules
			? PriceRules->CalculateSellPrice(*ItemRow)
			: 0;

		SellPriceText->SetText(
			Price > 0
			? FText::Format(
				FText::FromString(TEXT("판매가: {0}")),
				FText::AsNumber(Price))
			: FText::FromString(TEXT("판매 불가")));
	}

	if (QuantityText)
	{
		const FText StateText = FText::FromString(
			bInEquipped ? TEXT("착용 중") : TEXT("보관 중"));

		QuantityText->SetText(
			InEntry.RemainingActivations >= 0
			? FText::Format(
				FText::FromString(TEXT("{0} / 남은 발동: {1}")),
				StateText,
				FText::AsNumber(InEntry.RemainingActivations))
			: StateText);
	}

	return true;
}