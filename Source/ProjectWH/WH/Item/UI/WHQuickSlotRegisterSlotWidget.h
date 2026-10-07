//WHQuickSlotRegisterSlotWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHQuickSlotRegisterSlotWidget.generated.h"

class UTextBlock;
class UWHQuickSlotComponent;
class UImage;
class UBorder;
class UGridInventoryComponent;
class UWHItemTooltipWidget;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHQuickSlotRegisterSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 0이 첫 번째 등록 칸.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|QuickSlot",
		meta = (ClampMin = "0"))
	int32 RegistrationIndex = 0;

	// 다음 단계에서 등록 패널이 칸을 생성하면서 호출한다.
	void SetRegistrationIndex(int32 NewIndex);

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Tooltip")
	TSubclassOf<UWHItemTooltipWidget> ItemTooltipWidgetClass;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SlotNumberText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuantityText;
	
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;
	
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> SelectionFrame;

	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;

	virtual bool NativeOnDrop(
		const FGeometry& Geometry,
		const FDragDropEvent& Event,
		UDragDropOperation* Operation) override;

	virtual FReply NativeOnMouseButtonDown(
		const FGeometry& Geometry,
		const FPointerEvent& Event) override;

private:
	void BindComponents();
	void RefreshTooltip();
	bool bTooltipHovered = false;

	UPROPERTY(Transient)
	TObjectPtr<UWHQuickSlotComponent> QuickSlots;

	UFUNCTION()
	void RefreshSlot();
	
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;
};
