//WHQuickSlotComponent.cpp

#include "WHQuickSlotComponent.h"

#include "Engine/DataTable.h"
#include "GameFramework/PlayerState.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "WH/Item/UI/WHQuickSlotHUDWidget.h"

#include "WH/Core/WHPlayerController.h"
#include "WH/Item/Components/WHItemUseComponent.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemUseEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"

UWHQuickSlotComponent::UWHQuickSlotComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UWHQuickSlotComponent::IsLocalOwner() const
{
	const AWHPlayerController* PC =
		Cast<AWHPlayerController>(GetOwner());

	return PC && PC->IsLocalController();
}

void UWHQuickSlotComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalOwner())
	{
		return;
	}

	SlotCount = FMath::Clamp(SlotCount, 1, 10);
	RegisteredItemIds.Init(NAME_None, SlotCount);

	// 보유 아이템의 복제가 도착하기 전일 수 있으므로 초기값은 ID만 보관한다.
	// 사용 시 실제 보유 스택과 사용 가능한 Fragment를 다시 검사한다.
	for (int32 Index = 0;
		Index < FMath::Min(SlotCount, InitialItemIds.Num());
		++Index)
	{
		RegisteredItemIds[Index] = InitialItemIds[Index];
	}

	SelectedIndex = 0;

	// 봉인 중: HUD를 만들지 않고 Q·E 요청에도 반응하지 않는다
	if (bSealed)
	{
		return;
	}

	AWHPlayerController* PC = CastChecked<AWHPlayerController>(GetOwner());
	
	InventoryComponent =
	PC->PlayerState
	? PC->PlayerState->FindComponentByClass<UGridInventoryComponent>()
	: nullptr;

	if (InventoryComponent)
	{
		InventoryComponent->OnInventoryChanged.AddUniqueDynamic(
			this, &ThisClass::HandleInventoryChanged);
	}

	PC->OnQuickSlotItemUsed.AddUniqueDynamic(
		this, &ThisClass::UseSelectedItem);

	PC->OnQuickSlotMenuRequested.AddUniqueDynamic(
		this, &ThisClass::RequestSelectionMenu);

	PC->OnQuickSlotNextRequested.AddUniqueDynamic(
		this, &ThisClass::SelectNextItem);

	if (QuickSlotHUDClass)
	{
		QuickSlotHUD = CreateWidget<UWHQuickSlotHUDWidget>(
			PC, QuickSlotHUDClass);

		if (QuickSlotHUD)
		{
			QuickSlotHUD->AddToViewport(0);
		}
	}
	
	OnQuickSlotChanged.Broadcast();
}

void UWHQuickSlotComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (AWHPlayerController* PC = Cast<AWHPlayerController>(GetOwner()))
	{
		PC->OnQuickSlotItemUsed.RemoveDynamic(
			this, &ThisClass::UseSelectedItem);

		PC->OnQuickSlotMenuRequested.RemoveDynamic(
			this, &ThisClass::RequestSelectionMenu);

		PC->OnQuickSlotNextRequested.RemoveDynamic(
			this, &ThisClass::SelectNextItem);
	}
	
	if (InventoryComponent)
	{
		InventoryComponent->OnInventoryChanged.RemoveDynamic(
			this, &ThisClass::HandleInventoryChanged);
	}

	InventoryComponent = nullptr;

	Super::EndPlay(EndPlayReason);
}

FGuid UWHQuickSlotComponent::FindUsableInstance(FName ItemId) const
{
	const AWHPlayerController* PC =
		Cast<AWHPlayerController>(GetOwner());

	if (!PC || !PC->IsLocalController()
		|| !PC->PlayerState || ItemId.IsNone())
	{
		return FGuid();
	}

	UGridInventoryComponent* Inventory =
		PC->PlayerState->FindComponentByClass<UGridInventoryComponent>();

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return FGuid();
	}

	const FWHItemDefinitionRowStruct* Row =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			ItemId, TEXT("QuickSlot"), false);

	if (!Row || Row->EquipmentType != EGridEquipmentSlot::None)
	{
		return FGuid();
	}

	const UWHItemDefinitionDataAsset* Definition =
		Row->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		return FGuid();
	}

	bool bHasUseEffect = false;

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		const UWHItemUseEffectFragment* UseFragment =
			Cast<UWHItemUseEffectFragment>(Fragment);

		if (UseFragment && !UseFragment->Effects.IsEmpty())
		{
			bHasUseEffect = true;
			break;
		}
	}

	if (!bHasUseEffect)
	{
		return FGuid();
	}

	for (const FGridInventorySlot& Entry : Inventory->GetSlotsView())
	{
		if (Entry.Item
			&& !Entry.bDetached
			&& Entry.EquippedSlot == EGridEquipmentSlot::None
			&& Entry.Item->GetDefinitionId() == ItemId
			&& Entry.Item->GetQuantity() > 0)
		{
			return Entry.InstanceId;
		}
	}

	return FGuid();
}

bool UWHQuickSlotComponent::RegisterItem(int32 Index, FName ItemId)
{
	if (!IsLocalOwner() || !RegisteredItemIds.IsValidIndex(Index))
	{
		return false;
	}

	if (!ItemId.IsNone())
	{
		if (!FindUsableInstance(ItemId).IsValid())
		{
			return false;
		}

		// 같은 종류를 여러 등록 칸에 중복 배치하지 않는다.
		for (int32 OtherIndex = 0;
			OtherIndex < RegisteredItemIds.Num();
			++OtherIndex)
		{
			if (OtherIndex != Index && RegisteredItemIds[OtherIndex] == ItemId)
			{
				RegisteredItemIds[OtherIndex] = NAME_None;
			}
		}
	}

	RegisteredItemIds[Index] = ItemId;
	OnQuickSlotChanged.Broadcast();
	return true;
}

void UWHQuickSlotComponent::UseSelectedItem()
{
	if (!IsLocalOwner()
		|| !RegisteredItemIds.IsValidIndex(SelectedIndex))
	{
		return;
	}

	const FName ItemId = RegisteredItemIds[SelectedIndex];
	const FGuid InstanceId = FindUsableInstance(ItemId);

	if (!InstanceId.IsValid())
	{
		UE_LOG(LogTemp, Log,
			TEXT("[WHQuickSlot] No usable item. Index=%d Item=%s"),
			SelectedIndex, *ItemId.ToString());
		return;
	}

	UWHItemUseComponent* ItemUse =
		GetOwner()->FindComponentByClass<UWHItemUseComponent>();

	if (!ItemUse)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHQuickSlot] WHItemUseComponent not found."));
		return;
	}

	UE_LOG(LogTemp, Log,
		TEXT("[WHQuickSlot] Use Item=%s Instance=%s"),
		*ItemId.ToString(), *InstanceId.ToString());

	ItemUse->RequestUseItem(InstanceId);
}

void UWHQuickSlotComponent::SelectNextItem()
{
	const int32 Count = RegisteredItemIds.Num();

	for (int32 Offset = 1; Offset <= Count; ++Offset)
	{
		const int32 CandidateIndex = (SelectedIndex + Offset) % Count;

		if (SelectSlot(CandidateIndex))
		{
			return;
		}
	}
}

void UWHQuickSlotComponent::RequestSelectionMenu()
{
	UE_LOG(LogTemp, Log, TEXT("[WHQuickSlot] Selection menu requested."));
	OnSelectionMenuRequested.Broadcast();
}

int32 UWHQuickSlotComponent::GetSlotCount() const
{
	return SlotCount;
}

FName UWHQuickSlotComponent::GetRegisteredItemId(const int32 Index) const
{
	return RegisteredItemIds.IsValidIndex(Index)
		? RegisteredItemIds[Index]
		: NAME_None;
}

int32 UWHQuickSlotComponent::GetSelectedIndex() const
{
	return SelectedIndex;
}

bool UWHQuickSlotComponent::SelectSlot(const int32 Index)
{
	if (!RegisteredItemIds.IsValidIndex(Index) || RegisteredItemIds[Index].IsNone())
	{
		return false;
	}

	if (SelectedIndex != Index)
	{
		SelectedIndex = Index;
		OnQuickSlotChanged.Broadcast();
	}

	return true;
}

bool UWHQuickSlotComponent::HasOwnedQuantity(const FName ItemId) const
{
	if (!InventoryComponent || ItemId.IsNone())
	{
		return false;
	}

	for (const FGridInventorySlot& Entry : InventoryComponent->GetSlotsView())
	{
		if (Entry.Item
			&& !Entry.bDetached
			&& Entry.EquippedSlot == EGridEquipmentSlot::None
			&& Entry.Item->GetDefinitionId() == ItemId
			&& Entry.Item->GetQuantity() > 0)
		{
			return true;
		}
	}

	return false;
}

void UWHQuickSlotComponent::HandleInventoryChanged()
{
	if (!IsLocalOwner())
	{
		return;
	}

	if (!bKeepRegisteredWhenEmpty)
	{
		bool bSelectedItemRemoved = false;

		for (int32 Index = 0; Index < RegisteredItemIds.Num(); ++Index)
		{
			const FName ItemId = RegisteredItemIds[Index];

			if (!ItemId.IsNone() && !HasOwnedQuantity(ItemId))
			{
				bSelectedItemRemoved |= (SelectedIndex == Index);
				RegisteredItemIds[Index] = NAME_None;
			}
		}

		if (bSelectedItemRemoved)
		{
			for (int32 Offset = 1; Offset <= RegisteredItemIds.Num(); ++Offset)
			{
				const int32 CandidateIndex =
					(SelectedIndex + Offset) % RegisteredItemIds.Num();

				if (!RegisteredItemIds[CandidateIndex].IsNone())
				{
					SelectedIndex = CandidateIndex;
					break;
				}
			}
		}
	}

	OnQuickSlotChanged.Broadcast();
}
void UWHQuickSlotComponent::SaveRunState(FWHRunSavePlayerStruct& OutState) const
{
	OutState.QuickSlotItemIds = RegisteredItemIds;
}

void UWHQuickSlotComponent::LoadRunState(const FWHRunSavePlayerStruct& InState)
{
	if (!IsLocalOwner())
	{
		return;
	}

	// 초기 등록값과 같이 ID만 넣는다. 사용할 때 실제 보유 스택을 다시 찾는다
	for (int32 Index = 0; Index < RegisteredItemIds.Num(); ++Index)
	{
		RegisteredItemIds[Index] = InState.QuickSlotItemIds.IsValidIndex(Index) ? InState.QuickSlotItemIds[Index] : NAME_None;
	}
	OnQuickSlotChanged.Broadcast();
}
