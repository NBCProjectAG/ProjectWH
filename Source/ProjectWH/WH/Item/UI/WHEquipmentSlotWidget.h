//WHEquipmentSlotWidget.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryWidgets.h"
#include "WHEquipmentSlotWidget.generated.h"

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHEquipmentSlotWidget : public UGridEquipmentSlotWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnDragCancelled(
		const FDragDropEvent& Event,
		UDragDropOperation* Operation) override;
};