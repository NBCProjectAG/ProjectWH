//WHQuickSlotMenuEntryWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHQuickSlotMenuEntryWidget.generated.h"

class UBorder;
class UButton;
class UGridInventoryComponent;
class UImage;
class UTextBlock;
class UWHQuickSlotComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FWHQuickSlotMenuEntrySelectedDelegate,
	int32,
	SelectedIndex);

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHQuickSlotMenuEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|QuickSlot",
		meta = (ClampMin = "0"))
	int32 EntryIndex = 0;

	UPROPERTY(BlueprintAssignable, Category = "WH|QuickSlot")
	FWHQuickSlotMenuEntrySelectedDelegate OnEntrySelected;

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> SelectionFrame;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SlotNumberText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuantityText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHQuickSlotComponent> QuickSlots;

	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	UFUNCTION()
	void RefreshEntry();

	UFUNCTION()
	void HandleSelectButtonClicked();
};