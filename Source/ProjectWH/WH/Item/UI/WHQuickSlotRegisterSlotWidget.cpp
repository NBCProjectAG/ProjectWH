//WHQuickSlotRegisterSlotWidget.cpp

#include "WHQuickSlotRegisterSlotWidget.h"

#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "InputCoreTypes.h"
#include "Components/Border.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryWidgets.h"

#include "WH/Item/Components/WHQuickSlotComponent.h"

void UWHQuickSlotRegisterSlotWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (SlotNumberText)
	{
		SlotNumberText->SetText(FText::AsNumber(RegistrationIndex + 1));
	}

	if (IsDesignTime())
	{
		if (QuantityText)
		{
			QuantityText->SetText(FText::AsNumber(3));
		}
	}
}

void UWHQuickSlotRegisterSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 빈칸 영역도 드롭을 받을 수 있게 한다.
	SetVisibility(ESlateVisibility::Visible);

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
			this, &ThisClass::RefreshSlot);
	}

	if (InventoryComponent)
	{
	}

	if (QuickSlots)
	{
		QuickSlots->OnQuickSlotChanged.AddUniqueDynamic(
			this, &ThisClass::RefreshSlot);
	}

	RefreshSlot();
}

void UWHQuickSlotRegisterSlotWidget::NativeDestruct()
{
	if (QuickSlots)
	{
		QuickSlots->OnQuickSlotChanged.RemoveDynamic(
			this, &ThisClass::RefreshSlot);
	}
	
	if (InventoryComponent)
	{
	}

	InventoryComponent = nullptr;

	QuickSlots = nullptr;
	Super::NativeDestruct();
}

void UWHQuickSlotRegisterSlotWidget::SetRegistrationIndex(int32 NewIndex)
{
	RegistrationIndex = NewIndex;
	RefreshSlot();
}

void UWHQuickSlotRegisterSlotWidget::RefreshSlot()
{
	if (SelectionFrame)
	{
		SelectionFrame->SetBrushColor(FLinearColor::Transparent);
	}
	
	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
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
	
	if (SlotNumberText)
	{
		SlotNumberText->SetText(FText::AsNumber(RegistrationIndex + 1));
	}

	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (QuantityText)
	{
		QuantityText->SetText(FText::GetEmpty());
	}

	if (!QuickSlots)
	{
		return;
	}

	const FName ItemId = QuickSlots->GetRegisteredItemId(RegistrationIndex);

	if (ItemId.IsNone())
	{
		return;
	}
	
	if (SelectionFrame
	&& QuickSlots->GetSelectedIndex() == RegistrationIndex)
	{
		SelectionFrame->SetBrushColor(FLinearColor(1.0f, 0.75f, 0.1f, 1.0f));
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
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

bool UWHQuickSlotRegisterSlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(Operation);

	if (!Drag)
	{
		return Super::NativeOnDrop(Geometry, Event, Operation);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHQuickSlot] Drop entered. Index=%d"), RegistrationIndex);

	APlayerController* PC = GetOwningPlayer();

	UWHQuickSlotComponent* CurrentQuickSlots =
		PC ? PC->FindComponentByClass<UWHQuickSlotComponent>() : nullptr;

	UGridInventoryComponent* CurrentInventory =
		PC && PC->PlayerState ? PC->PlayerState->FindComponentByClass<UGridInventoryComponent>() : nullptr;

	if (!PC || !PC->IsLocalController()
		|| !CurrentQuickSlots || !CurrentInventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHQuickSlot] Drop rejected: owner or components not ready."));
		return true;
	}

	if (Drag->Inventory != CurrentInventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHQuickSlot] Drop rejected: different inventory."));
		return true;
	}

	// 생성 시점에 준비되지 않았던 참조를 드롭 시점에 갱신합니다.
	if (QuickSlots != CurrentQuickSlots)
	{
		if (QuickSlots)
		{
			QuickSlots->OnQuickSlotChanged.RemoveDynamic(this, &ThisClass::RefreshSlot);
		}

		QuickSlots = CurrentQuickSlots;
		QuickSlots->OnQuickSlotChanged.AddUniqueDynamic(this, &ThisClass::RefreshSlot);
	}

	InventoryComponent = CurrentInventory;

	FGridInventorySlot InventoryEntry;

	if (!CurrentInventory->GetSlot(Drag->InstanceId, InventoryEntry)
		|| !InventoryEntry.Item)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHQuickSlot] Drop rejected: item not found."));
		return true;
	}

	const FName ItemId = InventoryEntry.Item->GetDefinitionId();
	const bool bRegistered = QuickSlots->RegisterItem(RegistrationIndex, ItemId);

	UE_LOG(LogTemp, Log,
		TEXT("[WHQuickSlot] Register Index=%d Item=%s Success=%s"),
		RegistrationIndex,
		*ItemId.ToString(),
		bRegistered ? TEXT("true") : TEXT("false"));

	RefreshSlot();

	// 등록 실패도 여기서 처리하여 바닥 버리기로 이어지지 않게 합니다.
	return true;
}

FReply UWHQuickSlotRegisterSlotWidget::NativeOnMouseButtonDown(
	const FGeometry& Geometry,
	const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton && QuickSlots)
	{
		QuickSlots->RegisterItem(RegistrationIndex, NAME_None);
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(Geometry, Event);
}