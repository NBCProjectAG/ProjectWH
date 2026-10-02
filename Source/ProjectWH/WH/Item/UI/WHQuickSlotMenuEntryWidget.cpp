//WHQuickSlotMenuEntryWidget.cpp

#include "WHQuickSlotMenuEntryWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Components/WHQuickSlotComponent.h"

void UWHQuickSlotMenuEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();

    if (APlayerController* PC = GetOwningPlayer())
    {
        QuickSlots = PC->FindComponentByClass<UWHQuickSlotComponent>();

        InventoryComponent =
            PC->PlayerState
            ? PC->PlayerState->FindComponentByClass<UGridInventoryComponent>()
            : nullptr;
    }

    if (QuickSlots)
    {
        QuickSlots->OnQuickSlotChanged.AddUniqueDynamic(
            this, &ThisClass::RefreshEntry);
    }

    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.AddUniqueDynamic(
            this, &ThisClass::RefreshEntry);
    }

    if (SelectButton)
    {
        SelectButton->OnClicked.AddUniqueDynamic(
            this, &ThisClass::HandleSelectButtonClicked);
    }

    RefreshEntry();
}

void UWHQuickSlotMenuEntryWidget::NativeDestruct()
{
    if (QuickSlots)
    {
        QuickSlots->OnQuickSlotChanged.RemoveDynamic(
            this, &ThisClass::RefreshEntry);
    }

    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.RemoveDynamic(
            this, &ThisClass::RefreshEntry);
    }

    if (SelectButton)
    {
        SelectButton->OnClicked.RemoveDynamic(
            this, &ThisClass::HandleSelectButtonClicked);
    }

    InventoryComponent = nullptr;
    QuickSlots = nullptr;

    Super::NativeDestruct();
}

void UWHQuickSlotMenuEntryWidget::RefreshEntry()
{
    APlayerController* OwningPC = GetOwningPlayer();

    UGridInventoryComponent* ResolvedInventory =
        OwningPC && OwningPC->PlayerState
        ? OwningPC->PlayerState->FindComponentByClass<UGridInventoryComponent>()
        : nullptr;

    if (InventoryComponent != ResolvedInventory)
    {
        if (InventoryComponent)
        {
            InventoryComponent->OnInventoryChanged.RemoveDynamic(
                this, &ThisClass::RefreshEntry);
        }

        InventoryComponent = ResolvedInventory;
    }

    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.AddUniqueDynamic(
            this, &ThisClass::RefreshEntry);
    }
    
    if (SlotNumberText)
    {
        SlotNumberText->SetText(FText::AsNumber(EntryIndex + 1));
    }

    if (SelectionFrame)
    {
        SelectionFrame->SetBrushColor(FLinearColor::Transparent);
    }

    if (ItemIcon)
    {
        ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
    }

    if (ItemNameText)
    {
        ItemNameText->SetText(FText::GetEmpty());
    }

    if (QuantityText)
    {
        QuantityText->SetText(FText::GetEmpty());
    }

    if (EmptyText)
    {
        EmptyText->SetText(FText::FromString(TEXT("Empty")));
        EmptyText->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    if (!QuickSlots)
    {
        return;
    }

    const FName ItemId = QuickSlots->GetRegisteredItemId(EntryIndex);

    if (ItemId.IsNone())
    {
        return;
    }

    if (EmptyText)
    {
        EmptyText->SetVisibility(ESlateVisibility::Collapsed);
    }

    if (SelectionFrame
        && QuickSlots->GetSelectedIndex() == EntryIndex)
    {
        SelectionFrame->SetBrushColor(
            FLinearColor(1.0f, 0.75f, 0.1f, 1.0f));
    }

    if (!InventoryComponent)
    {
        return;
    }

    FGridItemDefinition Definition;

    if (!InventoryComponent->ResolveDefinition(ItemId, Definition))
    {
        return;
    }

    if (ItemIcon)
    {
        ItemIcon->SetBrushFromTexture(Definition.Icon.LoadSynchronous());
        ItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    if (ItemNameText)
    {
        ItemNameText->SetText(Definition.DisplayName);
    }

    int32 TotalQuantity = 0;

    for (const FGridInventorySlot& Entry : InventoryComponent->GetSlotsView())
    {
        if (Entry.Item
            && !Entry.bDetached
            && Entry.EquippedSlot == EGridEquipmentSlot::None
            && Entry.Item->GetDefinitionId() == ItemId)
        {
            TotalQuantity += Entry.Item->GetQuantity();
        }
    }

    if (QuantityText)
    {
        QuantityText->SetText(FText::AsNumber(TotalQuantity));
    }
}

void UWHQuickSlotMenuEntryWidget::HandleSelectButtonClicked()
{
    if (QuickSlots && QuickSlots->SelectSlot(EntryIndex))
    {
        OnEntrySelected.Broadcast(EntryIndex);
    }
}