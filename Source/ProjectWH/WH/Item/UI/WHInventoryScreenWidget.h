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
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION()
	void HandleWindowStateChanged(
		bool bInInventoryOpen,
		bool bInEquipmentOpen);
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> InventoryDropBlockArea;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> EquipmentDropBlockArea;
};