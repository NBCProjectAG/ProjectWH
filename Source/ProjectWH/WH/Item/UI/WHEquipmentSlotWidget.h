//WHEquipmentSlotWidget.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryWidgets.h"
#include "WHEquipmentSlotWidget.generated.h"

class UWHItemTooltipWidget;
class UBorder;
class UGridInventoryComponent;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHEquipmentSlotWidget : public UGridEquipmentSlotWidget
{
	GENERATED_BODY()
	
public:
	virtual void SetItem(
		UGridInventoryComponent* InInventory,
		FGuid InId,
		float InCellSize) override;

protected:
	virtual void NativeOnDragCancelled(
		const FDragDropEvent& Event,
		UDragDropOperation* Operation) override;
	
	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Tooltip")
	TSubclassOf<UWHItemTooltipWidget> ItemTooltipWidgetClass;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> RarityBorder;

	virtual void NativeOnMouseEnter(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;
	
private:
	void RefreshRarityBorder();
};