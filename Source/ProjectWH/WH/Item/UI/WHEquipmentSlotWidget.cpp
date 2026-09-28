//WHEquipmentSlotWidget.cpp

#include "WHEquipmentSlotWidget.h"

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "GridInventoryUIComponent.h"

#include "WH/Item/Components/WHItemUseComponent.h"
#include "WH/Item/UI/WHInventoryScreenWidget.h"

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