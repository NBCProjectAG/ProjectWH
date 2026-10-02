//WHRelicEntryWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WHRelicEntryWidget.generated.h"

class UGridInventoryComponent;
class UImage;
class UTextBlock;
class UDragDropOperation;
class UWHItemTooltipWidget;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHRelicEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetRelicEntry(const FWHRelicEntry& InEntry,UGridInventoryComponent* InInventoryComponent);

	void SetEmpty();
	
	void SetLocked(bool bInLocked);
	
	// INDEX_NONE이면 보관 슬롯, 0~2이면 착용 슬롯입니다.
	void SetSlotContext(UWHRelicComponent* InRelicComponent,int32 InEquipSlotIndex);

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry,	const FPointerEvent& InMouseEvent) override;
	
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	virtual void NativeOnDragDetected(const FGeometry& InGeometry,	const FPointerEvent& InMouseEvent,	UDragDropOperation*& OutOperation) override;

	virtual bool NativeOnDrop(const FGeometry& InGeometry,	const FDragDropEvent& InDragDropEvent,	UDragDropOperation* InOperation) override;
	
	virtual void NativeOnDragCancelled(const FDragDropEvent& InDragDropEvent,UDragDropOperation* InOperation) override;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RemainingActivationsText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyText;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Tooltip")
	TSubclassOf<UWHItemTooltipWidget> ItemTooltipWidgetClass;

	virtual void NativeOnMouseEnter(const FGeometry& InGeometry,	const FPointerEvent& InMouseEvent) override;

	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	virtual void NativeDestruct() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHRelicComponent> RelicComponent;
	
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	FGuid RelicInstanceId;

	// 이 위젯이 담당하는 착용 슬롯 번호.
	// 보관 슬롯이면 INDEX_NONE입니다.
	int32 EquipSlotIndex = INDEX_NONE;
};