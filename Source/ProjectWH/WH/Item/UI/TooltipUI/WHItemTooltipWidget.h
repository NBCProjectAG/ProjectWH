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
class UVerticalBox;
class UWHItemInstanceStatsComponent;
class UWHSetSynergyComponent;
struct FWHRelicEntry;
struct FWHItemDefinitionRowStruct;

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
	// 컴포넌트 설정이 없어도 아이템의 세트 효과 설명을 표시합니다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Tooltip")
	TObjectPtr<UDataTable> SetSynergyTable;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<URichTextBlock> SetSynergyText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SetSynergyPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SetNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SetEquipmentCountText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> SetMembersBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> SetOptionsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SetStatusText;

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

	// 선택 대사. 설명과 별도 글꼴/색상 설정이 가능합니다.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FlavorText;

	// 소비 아이템/유물의 표시 전용 효과 설명.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EffectDescriptionText;

	// 장비에만 표시하는 설명 영역 제목.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WHDescriptionHeading;
	
	// 장비의 착용 부위: 머리, 의복, 무기 등.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EquipmentSlotText;

	// 해당 아이템이 실제 장착되어 있을 때만 표시.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EquippedStateText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SellPriceText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QuantityText;
	
private:
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> ObservedInventory;

	UPROPERTY(Transient)
	TObjectPtr<UWHItemInstanceStatsComponent> ObservedStats;

	UPROPERTY(Transient)
	TObjectPtr<UWHSetSynergyComponent> ObservedSetSynergy;

	FGuid ObservedInstanceId;

	void BindStatSources();
	void UnbindStatSources();
	void RefreshEquipmentInfo();
	void RefreshSetSynergyText();
	void RefreshDescriptionTexts(const FWHItemDefinitionRowStruct* ItemRow);

	UFUNCTION()
	void RefreshStatText();
};
