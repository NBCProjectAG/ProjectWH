//WHInventoryScreenWidget.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryWidgets.h"
#include "WHInventoryScreenWidget.generated.h"

class UBorder;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHInventoryScreenWidget : public UGridInventoryScreenWidget
{
	GENERATED_BODY()

public:
	bool ShouldDropAtLocation(const FVector2D& ScreenPosition) const;

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> InventoryDropBlockArea;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> EquipmentDropBlockArea;
};