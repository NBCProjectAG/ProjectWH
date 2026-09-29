// WHInventoryItemSlotWidget.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryWidgets.h"
#include "WHInventoryItemSlotWidget.generated.h"

class UWHItemTooltipWidget;
class UBorder;
class UGridInventoryComponent;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHInventoryItemSlotWidget : public UGridInventoryItemWidget
{
	GENERATED_BODY()
	
public:
	virtual void SetItem(
		UGridInventoryComponent* InInventory,
		FGuid InId,
		float InCellSize) override;

protected:
	virtual FReply NativeOnMouseButtonDoubleClick(
		const FGeometry& Geometry,
		const FPointerEvent& Event) override;
	
	virtual void NativeOnDragCancelled(
	const FDragDropEvent& Event,
	UDragDropOperation* Operation) override;
	
	UPROPERTY(EditDefaultsOnly, Category = "WH|Item|Tooltip")
	TSubclassOf<UWHItemTooltipWidget> ItemTooltipWidgetClass;

	virtual void NativeOnMouseEnter(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> RarityBorder;

private:
	bool HasUseEffectFragment() const;
	
	void RefreshRarityBorder();
};