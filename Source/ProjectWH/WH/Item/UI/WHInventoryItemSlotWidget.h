// WHInventoryItemSlotWidget.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryWidgets.h"
#include "WHInventoryItemSlotWidget.generated.h"

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHInventoryItemSlotWidget : public UGridInventoryItemWidget
{
	GENERATED_BODY()

protected:
	virtual FReply NativeOnMouseButtonDoubleClick(
		const FGeometry& Geometry,
		const FPointerEvent& Event) override;

private:
	bool HasUseEffectFragment() const;
};