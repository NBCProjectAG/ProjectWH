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
class URichTextBlock;
class UWHItemInstanceStatsComponent;
struct FWHRelicEntry;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHItemTooltipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetItem(
		UGridInventoryComponent* InInventory,
		FGuid InInstanceId);
	
	bool SetRelic(
	UGridInventoryComponent* InInventory,
	const FWHRelicEntry& InEntry,
	bool bInEquipped);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<URichTextBlock> StatsText;
	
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
	
private:
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> ObservedInventory;

	UPROPERTY(Transient)
	TObjectPtr<UWHItemInstanceStatsComponent> ObservedStats;

	FGuid ObservedInstanceId;

	void BindStatSources();
	void UnbindStatSources();

	UFUNCTION()
	void RefreshStatText();
};