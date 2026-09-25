#include "GridInventoryWidgets.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridEquipmentConfig.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "InputCoreTypes.h"

void UGridInventoryDrag::UpdatePreview()
{
    const FIntPoint Size = bRotated ? FIntPoint(ItemSize.Y, ItemSize.X) : ItemSize;
    const FVector2D DesignSize(Size.X * CellSize, Size.Y * CellSize);
    if (PreviewDesignBounds)
    {
        PreviewDesignBounds->SetWidthOverride(DesignSize.X);
        PreviewDesignBounds->SetHeightOverride(DesignSize.Y);
    }
    if (PreviewBounds)
    {
        PreviewBounds->SetWidthOverride(DesignSize.X * PreviewScale);
        PreviewBounds->SetHeightOverride(DesignSize.Y * PreviewScale);
    }
    Pivot = EDragPivot::TopLeft;
    // UMG offsets are fractions of the WHOLE visual, so this is always half ONE cell.
    Offset = FVector2D(-0.5 / FMath::Max(1, Size.X), -0.5 / FMath::Max(1, Size.Y));
}

void UGridInventoryDrag::Rotate()
{
    if (!bCanRotate) return;
    bRotated = !bRotated;
    UpdatePreview();
}

void UGridInventoryItemWidget::SetItem(UGridInventoryComponent* InInventory, FGuid InId, float InCellSize)
{
    Inventory = InInventory;
    InstanceId = InId;
    CellSize = FMath::Max(16.f, InCellSize);
    FGridInventorySlot Entry;
    FGridItemDefinition Definition;
    const bool bHasItem = Inventory && Inventory->GetSlot(InstanceId, Entry) && Entry.Item;
    const bool bHasDefinition = bHasItem && Inventory->ResolveDefinition(Entry.Item->GetDefinitionId(), Definition);
    UTexture2D* Texture = bHasDefinition ? Definition.Icon.LoadSynchronous() : nullptr;
    const bool bShowIcon = ItemIcon && Texture;
    if (ItemIcon)
    {
        ItemIcon->SetBrushFromTexture(Texture, true);
        ItemIcon->SetVisibility(bShowIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (ItemName)
    {
        const FText Name = bHasDefinition
            ? Definition.DisplayName : (bHasItem ? FText::FromName(Entry.Item->GetDefinitionId()) : FText::GetEmpty());
        ItemName->SetText(Name);
        ItemName->SetVisibility(bShowIcon ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    }
    if (QuantityText) QuantityText->SetText(bHasItem && Entry.Item->GetQuantity() > 1
        ? FText::AsNumber(Entry.Item->GetQuantity()) : FText::GetEmpty());
    SetToolTipText(bHasItem ? FText::FromString(TEXT("Drag to move / equip. Double-click to equip. Right-click to unequip.")) : FText::GetEmpty());
}

FReply UGridInventoryItemWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    FGridInventorySlot Entry;
    if (!Inventory || !Inventory->GetSlot(InstanceId, Entry)) return FReply::Unhandled();
    if (Event.GetEffectingButton() == EKeys::RightMouseButton && Entry.EquippedSlot != EGridEquipmentSlot::None)
    {
        Inventory->RequestUnequip(InstanceId, FIntPoint(-1, -1), Entry.bRotated);
        return FReply::Handled();
    }
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        return FReply::Handled().DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
    }
    return Super::NativeOnMouseButtonDown(Geometry, Event);
}

FReply UGridInventoryItemWidget::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
    FGridInventorySlot Entry;
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Inventory && Inventory->GetSlot(InstanceId, Entry))
    {
        if (Entry.EquippedSlot != EGridEquipmentSlot::None)
            Inventory->RequestUnequip(InstanceId, FIntPoint(-1, -1), Entry.bRotated);
        else if (Entry.EquipmentType != EGridEquipmentSlot::None)
            Inventory->RequestReplaceEquipped(InstanceId, Entry.EquipmentType);
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDoubleClick(Geometry, Event);
}

void UGridInventoryItemWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& Operation)
{
    FGridInventorySlot Entry;
    if (!Inventory || !Inventory->GetSlot(InstanceId, Entry) || !Entry.Item) return;
    UGridInventoryDrag* Drag = NewObject<UGridInventoryDrag>();
    Drag->Inventory = Inventory;
    Drag->InstanceId = InstanceId;
    Drag->bRotated = Entry.bRotated;
    Drag->bCanRotate = Entry.bCanRotate;
    Drag->ItemSize = Entry.Size;
    Drag->CellSize = DragGrid ? DragGrid->CellSize : CellSize;
    const FGeometry& GridGeometry = DragGrid && DragGrid->GetCachedGeometry().GetLocalSize().X > 0.f
        ? DragGrid->GetCachedGeometry() : Geometry;
    // The decorator lives outside the HUD ScaleBox; reproduce the grid's physical size
    // while accounting for the viewport DPI that UMG applies to drag decorators itself.
    Drag->PreviewScale = GridGeometry.GetAccumulatedLayoutTransform().GetScale()
        / FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
    UClass* VisualClass = Entry.EquippedSlot != EGridEquipmentSlot::None && DragGrid && DragGrid->ItemWidgetClass
        ? DragGrid->ItemWidgetClass.Get() : GetClass();
    UGridInventoryItemWidget* Visual = CreateWidget<UGridInventoryItemWidget>(this, VisualClass);
    if (Visual)
    {
        Visual->SetItem(Inventory, InstanceId, Drag->CellSize);
        Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
        Drag->PreviewBounds = NewObject<USizeBox>(Drag);
        Drag->PreviewDesignBounds = NewObject<USizeBox>(Drag);
        UScaleBox* Scale = NewObject<UScaleBox>(Drag);
        Scale->SetStretch(EStretch::ScaleToFit);
        Drag->PreviewBounds->AddChild(Scale);
        Scale->AddChild(Drag->PreviewDesignBounds);
        Drag->PreviewDesignBounds->AddChild(Visual);
        Drag->PreviewBounds->SetVisibility(ESlateVisibility::HitTestInvisible);
        Drag->DefaultDragVisual = Drag->PreviewBounds;
    }
    Drag->UpdatePreview();
    Operation = Drag;
}

bool UGridInventoryItemWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(Operation);
    if (!Drag || !Inventory || Drag->Inventory != Inventory || Event.IsShiftDown()) return false;
    FGridInventorySlot Source, Target;
    if (Drag->InstanceId == InstanceId) return false; // Let the grid handle self-overlap moves.
    if (!Inventory->GetSlot(Drag->InstanceId, Source) || !Inventory->GetSlot(InstanceId, Target)
        || !Source.Item || !Target.Item) return false;
    if (Source.EquippedSlot != EGridEquipmentSlot::None) return false;
    const int32 Count = FMath::Min(Source.Item->GetQuantity(), Target.Item->GetMaxStackSize() - Target.Item->GetQuantity());
    Inventory->RequestMerge(Drag->InstanceId, InstanceId, Count);
    return true;
}

void UGridEquipmentSlotWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (SlotLabel) SlotLabel->SetText(SlotTitle);
}

void UGridEquipmentSlotWidget::Refresh(UGridInventoryComponent* InInventory)
{
    SetItem(InInventory, InInventory ? InInventory->GetEquippedItem(EquipmentSlot) : FGuid(), 40.f);
    if (SlotLabel) SlotLabel->SetText(SlotTitle);
    if (ItemName && !InstanceId.IsValid()) ItemName->SetText(NSLOCTEXT("GridInventory", "EmptySlot", "Empty"));
}

bool UGridEquipmentSlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(Operation);
    if (!Drag || !Inventory || Drag->Inventory != Inventory) return false;
    Inventory->RequestReplaceEquipped(Drag->InstanceId, EquipmentSlot);
    return true;
}

void UGridInventoryPanelWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (IsDesignTime()) RebuildGrid(DesignerGridSize);
}

void UGridInventoryPanelWidget::RebuildGrid(FIntPoint Size)
{
    if (!InventoryCanvas || !GridSizeBox) return;
    InventoryCanvas->ClearChildren();
    CellSize = FMath::Clamp(CellSize, 16.f, 128.f);
    Size.X = FMath::Clamp(Size.X, 1, 128);
    Size.Y = FMath::Clamp(Size.Y, 1, 128);
    GridSizeBox->SetWidthOverride(Size.X * CellSize);
    GridSizeBox->SetHeightOverride(Size.Y * CellSize);
    if (!CellWidgetClass || Size.X * Size.Y > 4096) return;
    for (int32 Y = 0; Y < Size.Y; ++Y)
    for (int32 X = 0; X < Size.X; ++X)
    {
        UUserWidget* Cell = WidgetTree->ConstructWidget<UUserWidget>(CellWidgetClass);
        if (!Cell) continue;
        Cell->SetVisibility(ESlateVisibility::HitTestInvisible);
        UCanvasPanelSlot* CanvasSlot = InventoryCanvas->AddChildToCanvas(Cell);
        CanvasSlot->SetPosition(FVector2D(X * CellSize, Y * CellSize));
        CanvasSlot->SetSize(FVector2D(CellSize, CellSize));
    }
}

void UGridInventoryPanelWidget::Refresh(UGridInventoryComponent* InInventory)
{
    // UUserWidget defaults to SelfHitTestInvisible. With decorative, non-hit-testable
    // cells that leaves no drop target over empty space, even though the grid is drawn.
    if (GetVisibility() == ESlateVisibility::SelfHitTestInvisible)
        SetVisibility(ESlateVisibility::Visible);
    Inventory = InInventory;
    RebuildGrid(Inventory ? Inventory->GetGridSize() : DesignerGridSize);
    if (!Inventory || !ItemWidgetClass || !InventoryCanvas) return;
    for (const FGridInventorySlot& Entry : Inventory->GetSlotsView())
    {
        if (Entry.bDetached) continue;
        UGridInventoryItemWidget* Item = WidgetTree->ConstructWidget<UGridInventoryItemWidget>(ItemWidgetClass);
        if (!Item) continue;
        // The item itself receives pointer events; its artwork and labels do not.
        Item->SetVisibility(ESlateVisibility::Visible);
        Item->SetDragGrid(this);
        Item->SetItem(Inventory, Entry.InstanceId, CellSize);
        UCanvasPanelSlot* CanvasSlot = InventoryCanvas->AddChildToCanvas(Item);
        const FIntPoint Size = Entry.GetOccupiedSize();
        CanvasSlot->SetPosition(FVector2D(Entry.TopLeft.X * CellSize, Entry.TopLeft.Y * CellSize));
        CanvasSlot->SetSize(FVector2D(Size.X * CellSize, Size.Y * CellSize));
        CanvasSlot->SetZOrder(1);
    }
}

bool UGridInventoryPanelWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(Operation);
    if (!Drag || !Inventory || Drag->Inventory != Inventory || !InventoryCanvas) return false;
    const FVector2D Local = InventoryCanvas->GetCachedGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition());
    const FIntPoint Target(FMath::FloorToInt(Local.X / CellSize), FMath::FloorToInt(Local.Y / CellSize));
    FGridInventorySlot Entry;
    if (!Inventory->GetSlot(Drag->InstanceId, Entry)) return true;
    if (Entry.EquippedSlot != EGridEquipmentSlot::None)
        Inventory->RequestUnequip(Drag->InstanceId, Target, Drag->bRotated);
    else if (Event.IsShiftDown() && Entry.Item)
        Inventory->RequestSplit(Drag->InstanceId, Entry.Item->GetQuantity() / 2, Target, Drag->bRotated);
    else Inventory->RequestMove(Drag->InstanceId, Target, Drag->bRotated);
    return true;
}

void UGridInventoryScreenWidget::SetInventory(UGridInventoryComponent* InInventory)
{
    if (Inventory)
    {
        Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::Refresh);
        Inventory->OnRequestResult.RemoveDynamic(this, &ThisClass::ReceiveResult);
    }
    Inventory = InInventory;
    if (Inventory)
    {
        Inventory->OnInventoryChanged.AddDynamic(this, &ThisClass::Refresh);
        Inventory->OnRequestResult.AddDynamic(this, &ThisClass::ReceiveResult);
    }
    Refresh();
}

void UGridInventoryScreenWidget::Refresh()
{
    if (InventoryWindow) InventoryWindow->Refresh(Inventory);
    if (EquipmentWindow) EquipmentWindow->Refresh(Inventory, InventoryWindow ? InventoryWindow->GetInventoryPanel() : nullptr);
}

void UGridInventoryScreenWidget::ReceiveResult(EGridInventoryOperation Operation, FGuid Id, EGridInventoryResult Result)
{
    if (!StatusText) return;
    switch (Result)
    {
    case EGridInventoryResult::Success: StatusText->SetText(NSLOCTEXT("GridInventory", "Confirmed", "Change confirmed")); break;
    case EGridInventoryResult::NoSpace: StatusText->SetText(NSLOCTEXT("GridInventory", "NoSpace", "Not enough space — item kept in place")); break;
    case EGridInventoryResult::SlotOccupied: StatusText->SetText(NSLOCTEXT("GridInventory", "Occupied", "Slot occupied — unequip it first")); break;
    case EGridInventoryResult::InvalidArgument: StatusText->SetText(NSLOCTEXT("GridInventory", "WrongSlot", "Item does not fit this slot or operation")); break;
    case EGridInventoryResult::RejectedByPolicy: StatusText->SetText(NSLOCTEXT("GridInventory", "PolicyRejected", "Equipment change is not allowed right now")); break;
    default: StatusText->SetText(NSLOCTEXT("GridInventory", "Rejected", "Request rejected — try again")); break;
    }
}

void UGridInventoryScreenWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if (!IsValid(Inventory))
    {
        if (APlayerController* PC = GetOwningPlayer())
            if (APlayerState* PS = PC->PlayerState)
                if (UGridInventoryComponent* Component = PS->FindComponentByClass<UGridInventoryComponent>()) SetInventory(Component);
    }
}

FReply UGridInventoryScreenWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (!bEnableBuiltInHotkeys || Event.IsRepeat()) return Super::NativeOnKeyDown(Geometry, Event);
    if (Event.GetKey() == InventoryToggleKey) { ToggleInventoryWindow(); return FReply::Handled(); }
    if (Event.GetKey() == EquipmentToggleKey) { ToggleEquipmentWindow(); return FReply::Handled(); }
    if (Event.GetKey() == RotateItemKey)
    {
        if (UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(UWidgetBlueprintLibrary::GetDragDroppingContent()))
        {
            RotateDraggedItem();
            return FReply::Handled();
        }
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}

void UGridInventoryScreenWidget::RotateDraggedItem()
{
    if (UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(UWidgetBlueprintLibrary::GetDragDroppingContent()))
        if (Inventory && Drag->Inventory == Inventory) Drag->Rotate();
}

void UGridInventoryWindowWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestClose);
}

void UGridInventoryWindowWidget::RequestClose() { OnCloseRequested.Broadcast(); }

void UGridInventoryBagWindowWidget::Refresh(UGridInventoryComponent* Inventory)
{
    BoundInventory = Inventory;
    if (InventoryPanel) InventoryPanel->Refresh(Inventory);
}

void UGridInventoryBagWindowWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (ConsolidateButton) ConsolidateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Consolidate);
    if (SortButton) SortButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Sort);
}
void UGridInventoryBagWindowWidget::Consolidate() { if (BoundInventory) BoundInventory->RequestConsolidate(); }
void UGridInventoryBagWindowWidget::Sort() { if (BoundInventory) BoundInventory->RequestSort(); }

void UGridEquipmentWindowWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (IsDesignTime()) Refresh(nullptr);
}

void UGridEquipmentWindowWidget::Refresh(UGridInventoryComponent* Inventory, UGridInventoryPanelWidget* DragGrid)
{
    if (!WidgetTree) return;
    TArray<UWidget*> Widgets;
    WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (UGridEquipmentSlotWidget* Entry = Cast<UGridEquipmentSlotWidget>(Widget))
        {
            const bool bEnabled = Inventory ? Inventory->IsEquipmentSlotEnabled(Entry->EquipmentSlot)
                : (IsDesignTime() && (bShowAllSlotsInDesigner || (PreviewEquipmentConfig && PreviewEquipmentConfig->EnabledParts.IsEnabled(Entry->EquipmentSlot))));
            Entry->SetVisibility(bEnabled ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
            Entry->SetDragGrid(DragGrid);
            Entry->Refresh(Inventory);
        }
    }
}

void UGridInventoryScreenWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (InventoryToggleButton) InventoryToggleButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleInventoryWindow);
    if (EquipmentToggleButton) EquipmentToggleButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleEquipmentWindow);
    if (InventoryWindow) InventoryWindow->OnCloseRequested.AddUniqueDynamic(this, &ThisClass::CloseInventoryWindow);
    if (EquipmentWindow) EquipmentWindow->OnCloseRequested.AddUniqueDynamic(this, &ThisClass::CloseEquipmentWindow);
    bInventoryOpen = bStartInventoryOpen;
    bEquipmentOpen = bStartEquipmentOpen;
    if (bOpenEquipmentAndInventoryTogether) bInventoryOpen = bEquipmentOpen = bStartInventoryOpen || bStartEquipmentOpen;
    ApplyWindowVisibility();
}

void UGridInventoryScreenWidget::ApplyWindowVisibility()
{
    if (InventoryWindow) InventoryWindow->SetVisibility(bInventoryOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (EquipmentWindow) EquipmentWindow->SetVisibility(bEquipmentOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UGridInventoryScreenWidget::SetInventoryWindowOpen(bool bOpen)
{
    const bool bChanged = bInventoryOpen != bOpen || (bOpenEquipmentAndInventoryTogether && bEquipmentOpen != bOpen);
    bInventoryOpen = bOpen;
    if (bOpenEquipmentAndInventoryTogether) bEquipmentOpen = bOpen;
    ApplyWindowVisibility();
    if (bChanged) OnWindowStateChanged.Broadcast(bInventoryOpen, bEquipmentOpen);
}
void UGridInventoryScreenWidget::SetEquipmentWindowOpen(bool bOpen)
{
    const bool bChanged = bEquipmentOpen != bOpen || (bOpenEquipmentAndInventoryTogether && bInventoryOpen != bOpen);
    bEquipmentOpen = bOpen;
    if (bOpenEquipmentAndInventoryTogether) bInventoryOpen = bOpen;
    ApplyWindowVisibility();
    if (bChanged) OnWindowStateChanged.Broadcast(bInventoryOpen, bEquipmentOpen);
}
void UGridInventoryScreenWidget::ToggleInventoryWindow() { SetInventoryWindowOpen(!bInventoryOpen); }
void UGridInventoryScreenWidget::ToggleEquipmentWindow() { SetEquipmentWindowOpen(!bEquipmentOpen); }
void UGridInventoryScreenWidget::CloseInventoryWindow() { SetInventoryWindowOpen(false); }
void UGridInventoryScreenWidget::CloseEquipmentWindow() { SetEquipmentWindowOpen(false); }

void UGridInventoryScreenWidget::NativeDestruct()
{
    OnScreenRemoved.Broadcast();
    if (Inventory)
    {
        Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::Refresh);
        Inventory->OnRequestResult.RemoveDynamic(this, &ThisClass::ReceiveResult);
    }
    Inventory = nullptr;
    Super::NativeDestruct();
}
