//WHItemPickup.cpp

#include "WHItemPickup.h"

#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"

#include "Components/SphereComponent.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"

#include "WH/Interaction/WHItemPickupInteractableComponent.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/Relic/WHItemRelicEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

AWHItemPickup::AWHItemPickup()
{
	// 부모가 묶어 둔 겹침 줍기(닿으면 자동으로 줍기)를 끈다
	Trigger->OnComponentBeginOverlap.Clear();
	// 상호작용 겹침 검사(WorldDynamic)에 잡히게
	Trigger->SetCollisionObjectType(ECC_WorldDynamic);
	Interactable = CreateDefaultSubobject<UWHItemPickupInteractableComponent>(TEXT("Interactable"));
}

int32 AWHItemPickup::ReceiveItems_Implementation(APawn* Pawn, FName InDefinitionId, int32 RequestedCount)
{
	if (!HasAuthority()
		|| !bCanCollect
		|| !IsValid(Pawn)
		|| InDefinitionId.IsNone()
		|| InDefinitionId != DefinitionId
		|| RequestedCount <= 0
		|| RequestedCount > Count)
	{
		return 0;
	}

	APlayerState* PlayerState = Pawn->GetPlayerState();

	UGridInventoryComponent* Inventory =
		IsValid(PlayerState)? PlayerState->FindComponentByClass<UGridInventoryComponent>()	: nullptr;

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return 0;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(InDefinitionId,	TEXT("PickupReceiveItems"));

	if (!ItemRow)
	{
		return 0;
	}

	// 프로젝트 아이템은 유효한 DA를 확인한 뒤 수집한다.
	const UWHItemDefinitionDataAsset* Definition =	ItemRow->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		UE_LOG(	LogTemp,Warning,TEXT("[WHPickup] Item=%s Definition load failed."),	*InDefinitionId.ToString());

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
		// 소비 아이템 등 일반 아이템은 기존 획득 방식 유지.
		if (ItemRow->EquipmentType == EGridEquipmentSlot::None)
		{
			return Super::ReceiveItems_Implementation(	Pawn,InDefinitionId,RequestedCount);
		}

		UWHItemInstanceStatsComponent* InstanceStats =
			PlayerState->FindComponentByClass<
				UWHItemInstanceStatsComponent>();

		if (!InstanceStats)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("[WHPickupStats] Adapter missing. Item=%s"),
				*InDefinitionId.ToString());

			return 0;
		}

		if (!bEquipmentStatsPrepared)
		{
			// 레벨에 배치한 신규 장비는 첫 획득 시도에서 옵션을 확정합니다.
			// 인벤토리가 가득 차서 획득에 실패해도 이 값을 보관합니다.
			TArray<FWHItemInstanceStatsStruct> NewPreparedEquipment;
			NewPreparedEquipment.Reserve(Count);

			FRandomStream RandomStream(FMath::Rand());

			for (int32 Index = 0; Index < Count; ++Index)
			{
				FWHItemInstanceStatsStruct NewEquipment;
				NewEquipment.DefinitionId = InDefinitionId;

				if (!InstanceStats->TryGenerateEquipmentRolls(
					InDefinitionId,
					RandomStream,
					NewEquipment.Rolls))
				{
					return 0;
				}

				NewPreparedEquipment.Add(MoveTemp(NewEquipment));
			}

			PreparedEquipment = MoveTemp(NewPreparedEquipment);
			bEquipmentStatsPrepared = true;
		}

		if (PreparedEquipment.Num() != Count)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("[WHPickupStats] Count mismatch. Item=%s Count=%d Prepared=%d"),
				*InDefinitionId.ToString(),
				Count,
				PreparedEquipment.Num());

			return 0;
		}

		int32 AddedCount = 0;

		for (int32 Index = 0; Index < RequestedCount; ++Index)
		{
			// 인벤토리 변경 이벤트가 발생하므로 전달 데이터를 복사합니다.
			const FWHItemInstanceStatsStruct EquipmentData =
				PreparedEquipment[Index];

			if (EquipmentData.DefinitionId != InDefinitionId)
			{
				break;
			}

			FGuid NewInstanceId;

			if (!InstanceStats->TryAddEquipmentWithRolls(
				InDefinitionId,
				EquipmentData.Rolls,
				NewInstanceId))
			{
				break;
			}

			++AddedCount;

			for (const FWHItemStatRollStruct& Roll : EquipmentData.Rolls)
			{
				UE_LOG(
					LogTemp,
					Log,
					TEXT("[WHPickupStats] Received Item=%s Instance=%s Tag=%s Bonus=%d"),
					*InDefinitionId.ToString(),
					*NewInstanceId.ToString(),
					*Roll.StatTag.ToString(),
					Roll.Bonus);
			}
		}

		if (AddedCount > 0)
		{
			// 실제로 전달한 장비의 기록만 제거합니다.
			PreparedEquipment.RemoveAt(0, AddedCount);
		}

		// 부모 TryCollect가 이 수량만큼 Count를 차감합니다.
		return AddedCount;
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

	UE_LOG(	LogTemp,Log,TEXT("[WHPickup] Relic=%s Added=%d Requested=%d"),	*InDefinitionId.ToString(),	AddedCount,	RequestedCount);

	return AddedCount;
}

void AWHItemPickup::BeginPlay()
{
	Super::BeginPlay();

	// 레벨에 배치한 Pickup은 바로 수집 가능.
	// 인벤토리에서 드롭하는 Pickup은 원본 제거까지 기다립니다.
	if (HasAuthority() && !bAwaitingInventoryRemoval)
	{
		ActivatePickup();
	}
}

bool AWHItemPickup::InitializeDroppedItem(
	FName InDefinitionId,
	int32 InCount,
	const FWHItemInstanceStatsStruct* EquipmentStats)
{
	if (!HasAuthority()
		|| InDefinitionId.IsNone()
		|| InCount <= 0)
	{
		return false;
	}

	if (EquipmentStats
		&& (InCount != 1
			|| EquipmentStats->DefinitionId != InDefinitionId))
	{
		return false;
	}

	bCanCollect = false;
	bAwaitingInventoryRemoval = true;

	DefinitionId = InDefinitionId;
	Count = InCount;

	PreparedEquipment.Reset();
	bEquipmentStatsPrepared = EquipmentStats != nullptr;

	if (EquipmentStats)
	{
		PreparedEquipment.Add(*EquipmentStats);
	}

	return true;
}

void AWHItemPickup::ActivatePickup()
{
	if (!HasAuthority() || IsActorBeingDestroyed())
	{
		return;
	}

	bAwaitingInventoryRemoval = false;
	bCanCollect = true;

	ForceNetUpdate();
}

bool AWHItemPickup::CanPickup(const APawn* Pawn) const
{
	// 클라는 bCanCollect를 모르니 남은 수량만 보고, 서버가 TryPickup에서 다시 확인한다
	return Pawn && Pawn->IsPlayerControlled() && Count > 0;
}

void AWHItemPickup::TryPickup(APawn* Pawn)
{
	// 부모 TryCollect는 트리거 겹침을 요구해서 F 거리(상호작용 범위)와 맞지 않는다. 같은 처리를 겹침 검사 없이 한다
	if (!HasAuthority() || !bCanCollect || !CanPickup(Pawn))
	{
		return;
	}

	const int32 AddedCount = FMath::Clamp(ReceiveItems(Pawn, DefinitionId, Count), 0, Count);
	Count -= AddedCount;

	if (Count == 0)
	{
		Destroy();
	}
	else if (AddedCount > 0)
	{
		ForceNetUpdate();
	}
}