// WHInventoryItemSlotWidget.cpp

#include "WHInventoryItemSlotWidget.h"

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Components/WHItemUseComponent.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemUseEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

bool UWHInventoryItemSlotWidget::HasUseEffectFragment() const
{
	if (!Inventory || !Inventory->ItemDefinitions || !InstanceId.IsValid())
	{
		return false;
	}

	FGridInventorySlot InventorySlot;

	if (!Inventory->GetSlot(InstanceId, InventorySlot) || !InventorySlot.Item)
	{
		return false;
	}

	// 장비는 기존 플러그인의 더블클릭 장착 동작을 사용한다.
	if (InventorySlot.EquipmentType != EGridEquipmentSlot::None)
	{
		return false;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
	Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
		InventorySlot.Item->GetDefinitionId(),
		TEXT("CheckItemUse"));

	if (!ItemRow || ItemRow->ItemDefinition.IsNull())
	{
		return false;
	}

	const UWHItemDefinitionDataAsset* Definition =
		ItemRow->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		return false;
	}

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		if (Cast<UWHItemUseEffectFragment>(Fragment))
		{
			return true;
		}
	}

	return false;
}

FReply UWHInventoryItemSlotWidget::NativeOnMouseButtonDoubleClick(
	const FGeometry& Geometry,
	const FPointerEvent& Event)
{
	UE_LOG(LogTemp, Log,
	TEXT("[WHItemUI] DoubleClick Instance=%s"),
	*InstanceId.ToString());
	
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton
		&& HasUseEffectFragment())
	{
		APlayerController* PlayerController = GetOwningPlayer();

		UWHItemUseComponent* ItemUseComponent =
			PlayerController
			? PlayerController->FindComponentByClass<UWHItemUseComponent>()
			: nullptr;

		if (ItemUseComponent)
		{
			ItemUseComponent->RequestUseItem(InstanceId);
			return FReply::Handled();
		}
	}

	return Super::NativeOnMouseButtonDoubleClick(Geometry, Event);
}