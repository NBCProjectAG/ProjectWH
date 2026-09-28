//WHItemPickup.cpp

#include "WHItemPickup.h"

#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"

#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemRelicEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

int32 AWHItemPickup::ReceiveItems_Implementation(
	APawn* Pawn,
	FName InDefinitionId,
	int32 RequestedCount)
{
	if (!HasAuthority()
		|| !IsValid(Pawn)
		|| InDefinitionId.IsNone()
		|| RequestedCount <= 0)
	{
		return 0;
	}

	APlayerState* PlayerState = Pawn->GetPlayerState();

	UGridInventoryComponent* Inventory =
		IsValid(PlayerState)
			? PlayerState->FindComponentByClass<UGridInventoryComponent>()
			: nullptr;

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return 0;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			InDefinitionId,
			TEXT("PickupReceiveItems"));

	if (!ItemRow)
	{
		return 0;
	}

	// 프로젝트 아이템은 유효한 DA를 확인한 뒤 수집한다.
	const UWHItemDefinitionDataAsset* Definition =
		ItemRow->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHPickup] Item=%s Definition load failed."),
			*InDefinitionId.ToString());

		return 0;
	}

	bool bIsRelic = false;

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		if (Cast<UWHItemRelicEffectFragment>(Fragment.Get()))
		{
			bIsRelic = true;
			break;
		}
	}

	if (!bIsRelic)
	{
		return Super::ReceiveItems_Implementation(
			Pawn,
			InDefinitionId,
			RequestedCount);
	}

	UWHRelicComponent* RelicComponent =
		PlayerState->FindComponentByClass<UWHRelicComponent>();

	// 유물은 전용 보관함이 없거나 가득 차도 일반 인벤토리로 보내지 않는다.
	if (!RelicComponent)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHPickup] Item=%s WHRelicComponent missing."),
			*InDefinitionId.ToString());

		return 0;
	}

	const int32 AddedCount =
		RelicComponent->AddRelic(InDefinitionId, RequestedCount);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHPickup] Relic=%s Added=%d Requested=%d"),
		*InDefinitionId.ToString(),
		AddedCount,
		RequestedCount);

	return AddedCount;
}