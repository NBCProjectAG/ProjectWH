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
#include "WH/Item/UI/TooltipUI/WHItemTooltipWidget.h"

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

	BindComponents();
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
		InventoryComponent->OnInventoryChanged.RemoveDynamic(this, &ThisClass::RefreshSlot);
	}
	bTooltipHovered = false;
	SetToolTip(nullptr);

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
	BindComponents();
	RefreshTooltip();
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

	// 생성 시점에 준비되지 않은 참조와 변경 알림도 다시 연결합니다.
	BindComponents();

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

void UWHQuickSlotRegisterSlotWidget::BindComponents()
{
	APlayerController* PC = GetOwningPlayer();
	UWHQuickSlotComponent* NewQuickSlots = PC
		? PC->FindComponentByClass<UWHQuickSlotComponent>() : nullptr;
	UGridInventoryComponent* NewInventory = PC && PC->PlayerState
		? PC->PlayerState->FindComponentByClass<UGridInventoryComponent>() : nullptr;
	if (QuickSlots != NewQuickSlots && IsValid(QuickSlots))
	{
		QuickSlots->OnQuickSlotChanged.RemoveDynamic(this, &ThisClass::RefreshSlot);
	}
	if (InventoryComponent != NewInventory && IsValid(InventoryComponent))
	{
		InventoryComponent->OnInventoryChanged.RemoveDynamic(this, &ThisClass::RefreshSlot);
	}
	QuickSlots = NewQuickSlots;
	InventoryComponent = NewInventory;
	if (IsValid(QuickSlots))
	{
		QuickSlots->OnQuickSlotChanged.AddUniqueDynamic(this, &ThisClass::RefreshSlot);
	}
	if (IsValid(InventoryComponent))
	{
		InventoryComponent->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::RefreshSlot);
	}
}

void UWHQuickSlotRegisterSlotWidget::NativeOnMouseEnter(
	const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	bTooltipHovered = true;
	BindComponents();
	RefreshTooltip();
}

void UWHQuickSlotRegisterSlotWidget::NativeOnMouseLeave(const FPointerEvent& Event)
{
	bTooltipHovered = false;
	SetToolTip(nullptr);
	Super::NativeOnMouseLeave(Event);
}

void UWHQuickSlotRegisterSlotWidget::RefreshTooltip()
{
	// 아이템 소진/등록 해제 시 이전 툴팁을 남기지 않습니다.
	SetToolTip(nullptr);
	if (!bTooltipHovered || !ItemTooltipWidgetClass || !GetOwningPlayer()
		|| !IsValid(QuickSlots) || !IsValid(InventoryComponent))
	{
		return;
	}
	const FName ItemId = QuickSlots->GetRegisteredItemId(RegistrationIndex);
	if (ItemId.IsNone())
	{
		return;
	}
	for (const FGridInventorySlot& Entry : InventoryComponent->GetSlotsView())
	{
		if (IsValid(Entry.Item.Get()) && !Entry.bDetached
			&& Entry.EquippedSlot == EGridEquipmentSlot::None
			&& Entry.Item->GetDefinitionId() == ItemId && Entry.Item->GetQuantity() > 0)
		{
			if (UWHItemTooltipWidget* Tooltip = CreateWidget<UWHItemTooltipWidget>(
				GetOwningPlayer(), ItemTooltipWidgetClass))
			{
				Tooltip->SetItem(InventoryComponent, Entry.InstanceId);
				SetToolTip(Tooltip);
			}
			return;
		}
	}
}
