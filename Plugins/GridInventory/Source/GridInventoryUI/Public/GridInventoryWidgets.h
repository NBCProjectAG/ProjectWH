#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/DragDropOperation.h"
#include "GridInventoryTypes.h"
#include "InputCoreTypes.h"
#include "GridInventoryWidgets.generated.h"

class UGridInventoryComponent;
class UCanvasPanel;
class USizeBox;
class UTextBlock;
class UBorder;
class UButton;
class UGridEquipmentConfig;
class UImage;
class UGridInventoryPanelWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGridWindowCloseRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGridWindowStateChanged, bool, bInventoryOpen, bool, bEquipmentOpen);

UCLASS()
class GRIDINVENTORYUI_API UGridInventoryDrag : public UDragDropOperation
{
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UGridInventoryComponent> Inventory;
    UPROPERTY()
    FGuid InstanceId;
    bool bRotated = false;
    bool bCanRotate = false;
    FIntPoint ItemSize = FIntPoint(1, 1);
    float CellSize = 40.f;
    float PreviewScale = 1.f;
    UPROPERTY()
    TObjectPtr<USizeBox> PreviewBounds;
    UPROPERTY()
    TObjectPtr<USizeBox> PreviewDesignBounds;
    void UpdatePreview();
    void Rotate();
};

/** Visual tree belongs to WBP_InventoryItem. Native code only updates named text and routes input. */
UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridInventoryItemWidget : public UUserWidget
{
    GENERATED_BODY()
    friend struct FGridInventoryWidgetTestAccess;
public:
    virtual void SetItem(UGridInventoryComponent* InInventory, FGuid InId, float InCellSize);
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FGuid InstanceId;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TObjectPtr<UGridInventoryComponent> Inventory;
    /** The bag supplies its cell size and item template for equipment-to-bag drags too. */
    void SetDragGrid(UGridInventoryPanelWidget* InGrid) { DragGrid = InGrid; }
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> ItemIcon;
    UPROPERTY()
    TObjectPtr<UGridInventoryPanelWidget> DragGrid;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> ItemName;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> QuantityText;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& Operation) override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;
    float CellSize = 40.f;
};

UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridEquipmentSlotWidget : public UGridInventoryItemWidget
{
    GENERATED_BODY()
    friend struct FGridInventoryWidgetTestAccess;
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment")
    EGridEquipmentSlot EquipmentSlot = EGridEquipmentSlot::Head;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment")
    FText SlotTitle;
    void Refresh(UGridInventoryComponent* InInventory);
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> SlotLabel;
    virtual void NativePreConstruct() override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;
};

/** Canvas position in the parent is editable; dimensions are derived from the server grid and CellSize. */
UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridInventoryPanelWidget : public UUserWidget
{
    GENERATED_BODY()
    friend struct FGridInventoryWidgetTestAccess;
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Appearance", meta=(ClampMin="16", ClampMax="128"))
    float CellSize = 40.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Appearance")
    TSubclassOf<UUserWidget> CellWidgetClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Appearance")
    TSubclassOf<UGridInventoryItemWidget> ItemWidgetClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Appearance")
    FIntPoint DesignerGridSize = FIntPoint(7, 10);
    void Refresh(UGridInventoryComponent* InInventory);
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UCanvasPanel> InventoryCanvas;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> GridSizeBox;
    UPROPERTY()
    TObjectPtr<UGridInventoryComponent> Inventory;
    virtual void NativePreConstruct() override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;
    void RebuildGrid(FIntPoint Size);
};

UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridInventoryWindowWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable, Category="Window")
    FGridWindowCloseRequested OnCloseRequested;
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> CloseButton;
    UFUNCTION()
    void RequestClose();
    virtual void NativeConstruct() override;
};

UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridInventoryBagWindowWidget : public UGridInventoryWindowWidget
{
    GENERATED_BODY()
public:
    void Refresh(UGridInventoryComponent* Inventory);
    UGridInventoryPanelWidget* GetInventoryPanel() const { return InventoryPanel; }
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> ConsolidateButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> SortButton;
    UPROPERTY()
    TObjectPtr<UGridInventoryComponent> BoundInventory;
    virtual void NativeConstruct() override;
    UFUNCTION()
    void Consolidate();
    UFUNCTION()
    void Sort();
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UGridInventoryPanelWidget> InventoryPanel;
};

UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridEquipmentWindowWidget : public UGridInventoryWindowWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment|Designer")
    TObjectPtr<UGridEquipmentConfig> PreviewEquipmentConfig;
    /** Designer-only layout aid. Does not enable slots on the server. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment|Designer")
    bool bShowAllSlotsInDesigner = false;
    void Refresh(UGridInventoryComponent* Inventory, UGridInventoryPanelWidget* DragGrid = nullptr);
protected:
    virtual void NativePreConstruct() override;
};

UCLASS(Abstract, Blueprintable)
class GRIDINVENTORYUI_API UGridInventoryScreenWidget : public UUserWidget
{
    GENERATED_BODY()
    friend struct FGridInventoryWidgetTestAccess;
public:
    /** Disable when the game routes Enhanced Input actions to this widget's public functions. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input")
    bool bEnableBuiltInHotkeys = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input")
    FKey InventoryToggleKey = EKeys::I;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input")
    FKey EquipmentToggleKey = EKeys::E;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input")
    FKey RotateItemKey = EKeys::R;
    UFUNCTION(BlueprintCallable, Category="Input")
    void RotateDraggedItem();
    /** UI preference only; completely independent of the equipment-parts configuration. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Windows")
    bool bOpenEquipmentAndInventoryTogether = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Windows")
    bool bStartInventoryOpen = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Windows")
    bool bStartEquipmentOpen = false;
    UFUNCTION(BlueprintCallable, Category="Windows")
    void ToggleInventoryWindow();
    UFUNCTION(BlueprintCallable, Category="Windows")
    void ToggleEquipmentWindow();
    /** Fired for keys, buttons and explicit setters, including tied windows. */
    UPROPERTY(BlueprintAssignable, Category="Windows")
    FGridWindowStateChanged OnWindowStateChanged;
    UPROPERTY(BlueprintAssignable, Category="Windows")
    FGridWindowCloseRequested OnScreenRemoved;
    UFUNCTION(BlueprintCallable, Category="Windows")
    void SetInventoryWindowOpen(bool bOpen);
    UFUNCTION(BlueprintCallable, Category="Windows")
    void SetEquipmentWindowOpen(bool bOpen);
    UFUNCTION(BlueprintPure, Category="Windows")
    bool IsInventoryWindowOpen() const { return bInventoryOpen; }
    UFUNCTION(BlueprintPure, Category="Windows")
    bool IsEquipmentWindowOpen() const { return bEquipmentOpen; }
    UFUNCTION(BlueprintCallable, Category="Inventory")
    void SetInventory(UGridInventoryComponent* InInventory);
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TObjectPtr<UGridInventoryComponent> Inventory;
protected:
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UGridInventoryBagWindowWidget> InventoryWindow;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UGridEquipmentWindowWidget> EquipmentWindow;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> InventoryToggleButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> EquipmentToggleButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> StatusText;
    UFUNCTION()
    void Refresh();
    UFUNCTION()
    void ReceiveResult(EGridInventoryOperation Operation, FGuid Id, EGridInventoryResult Result);
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeConstruct() override;
private:
    bool bInventoryOpen = false;
    bool bEquipmentOpen = false;
    void ApplyWindowVisibility();
    UFUNCTION()
    void CloseInventoryWindow();
    UFUNCTION()
    void CloseEquipmentWindow();
};
