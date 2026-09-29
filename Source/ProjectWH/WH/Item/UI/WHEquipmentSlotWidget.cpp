//WHEquipmentSlotWidget.cpp

#include "WHEquipmentSlotWidget.h"

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Components/Border.h"

#include "GridInventoryUIComponent.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Components/WHItemUseComponent.h"
#include "WH/Item/UI/WHInventoryScreenWidget.h"
#include "WH/Item/UI/TooltipUI/WHItemTooltipWidget.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHItemRarityType.h"


namespace WHEquipmentRarity
{
	FLinearColor GetBorderColor(EWHItemRarityType Rarity)
	{
		switch (Rarity)
		{
		case EWHItemRarityType::Common:
			return FLinearColor(0.55f, 0.55f, 0.55f, 1.0f);

		case EWHItemRarityType::Uncommon:
			return FLinearColor(0.20f, 0.80f, 0.25f, 1.0f);

		case EWHItemRarityType::Rare:
			return FLinearColor(0.15f, 0.45f, 1.00f, 1.0f);

		case EWHItemRarityType::Epic:
			return FLinearColor(0.65f, 0.25f, 0.95f, 1.0f);

		case EWHItemRarityType::Legendary:
			return FLinearColor(1.00f, 0.65f, 0.10f, 1.0f);

		default:
			return FLinearColor::Transparent;
		}
	}
}

void UWHEquipmentSlotWidget::SetItem(
	UGridInventoryComponent* InInventory,
	FGuid InId,
	float InCellSize)
{
	Super::SetItem(InInventory, InId, InCellSize);

	RefreshRarityBorder();
}

void UWHEquipmentSlotWidget::RefreshRarityBorder()
{
	if (!RarityBorder)
	{
		return;
	}

	RarityBorder->SetBrushColor(FLinearColor::Transparent);

	if (!Inventory || !Inventory->ItemDefinitions || !InstanceId.IsValid())
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!Inventory->GetSlot(InstanceId, InventorySlot)
		|| !InventorySlot.Item)
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			InventorySlot.Item->GetDefinitionId(),
			TEXT("RefreshEquipmentRarityBorder"));

	if (ItemRow)
	{
		RarityBorder->SetBrushColor(
			WHEquipmentRarity::GetBorderColor(ItemRow->Rarity));
	}
}

void UWHEquipmentSlotWidget::NativeOnDragCancelled(
	const FDragDropEvent& Event,
	UDragDropOperation* Operation)
{
	Super::NativeOnDragCancelled(Event, Operation);

	UGridInventoryDrag* Drag = Cast<UGridInventoryDrag>(Operation);

	if (!Drag
		|| Drag->Inventory != Inventory
		|| Drag->InstanceId != InstanceId
		|| Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return;
	}

	APlayerController* PlayerController = GetOwningPlayer();

	UGridInventoryUIComponent* InventoryUI =
		PlayerController
		? PlayerController->FindComponentByClass<UGridInventoryUIComponent>()
		: nullptr;

	UWHInventoryScreenWidget* Screen =
		InventoryUI
		? Cast<UWHInventoryScreenWidget>(InventoryUI->Screen.Get())
		: nullptr;

	if (!Screen)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHItemDropUI] WHInventoryScreenWidget not found."));
		return;
	}

	// UI가 닫히거나 중단된 상태에서는 버리지 않는다.
	if (!InventoryUI->IsInputActive())
	{
		return;
	}

	if (Screen->Inventory != Drag->Inventory)
	{
		return;
	}

	if (!Screen->ShouldDropAtLocation(Event.GetScreenSpacePosition()))
	{
		return;
	}

	UWHItemUseComponent* ItemUseComponent =
		PlayerController->FindComponentByClass<UWHItemUseComponent>();

	if (!ItemUseComponent)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHItemDropUI] WHItemUseComponent not found."));
		return;
	}

	UE_LOG(LogTemp, Log,
		TEXT("[WHItemDropUI] Request Instance=%s"),
		*Drag->InstanceId.ToString());

	ItemUseComponent->RequestDropItem(Drag->InstanceId);
}

void UWHEquipmentSlotWidget::NativeOnMouseEnter(
	const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(
		InGeometry,
		InMouseEvent);

	if (!ItemTooltipWidgetClass
		|| !Inventory
		|| !InstanceId.IsValid()
		|| !GetOwningPlayer())
	{
		return;
	}

	UWHItemTooltipWidget* Tooltip =
		CreateWidget<UWHItemTooltipWidget>(
			GetOwningPlayer(),
			ItemTooltipWidgetClass);

	if (!Tooltip)
	{
		return;
	}

	Tooltip->SetItem(
		Inventory,
		InstanceId);

	SetToolTip(Tooltip);
}