// WHQuickSlotHUDWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHQuickSlotHUDWidget.generated.h"

class UImage;
class UTextBlock;
class UVerticalBox;
class UWHQuickSlotComponent;
class UGridInventoryComponent;
class UWidgetAnimation;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHQuickSlotHUDWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MainItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MainQuantityText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SelectionList;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHQuickSlotComponent> QuickSlots;
	
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	bool bIsSelectionListOpen = false;
	bool bIsClosingSelectionList = false;

	UFUNCTION()
	void RefreshMainSlot();

	UFUNCTION()
	void ToggleSelectionList();
	
	bool bOwnsMenuInputMode = false;

	void BindSelectionEntries();
	void UnbindSelectionEntries();
	void CloseSelectionList();

	UFUNCTION()
	void HandleMenuEntrySelected(int32 SelectedIndex);
	
	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> OpenSelectionAnimation;
	
	void FinalizeCloseSelectionList();

	UFUNCTION()
	void HandleCloseAnimationFinished();
};