//WHRelicWindowWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRelicWindowWidget.generated.h"

class UGridInventoryComponent;
class UUniformGridPanel;
class UWHRelicComponent;
class UWHRelicEntryWidget;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHRelicWindowWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UUniformGridPanel> RelicGrid;

	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category = "WH|Relic")
	TSubclassOf<UWHRelicEntryWidget> RelicEntryWidgetClass;

	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category = "WH|Relic",
		meta = (ClampMin = "1"))
	int32 ColumnCount = 4;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHRelicComponent> RelicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	UFUNCTION(BlueprintCallable, Category = "WH|Relic")
	void RefreshRelics();
};