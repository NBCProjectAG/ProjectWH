//WHItemInstanceStatsComponent.cpp

#include "WHItemInstanceStatsComponent.h"

#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"

UWHItemInstanceStatsComponent::UWHItemInstanceStatsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHItemInstanceStatsComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(
		UWHItemInstanceStatsComponent,
		Entries,
		COND_OwnerOnly);
}

void UWHItemInstanceStatsComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* OwnerActor = GetOwner();

	Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<UGridInventoryComponent>()
		: nullptr;

	if (!Inventory)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHItemStats] GridInventoryComponent missing on %s."),
			*GetNameSafe(OwnerActor));

		return;
	}

	// 서버: 삭제된 장비의 기록 정리.
	// 클라이언트: 인벤토리와 옵션의 복제 도착 순서에 대응.
	Inventory->OnInventoryChanged.AddUniqueDynamic(
		this,
		&ThisClass::HandleInventoryChanged);

	HandleInventoryChanged();
}

void UWHItemInstanceStatsComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(Inventory))
	{
		Inventory->OnInventoryChanged.RemoveDynamic(
			this,
			&ThisClass::HandleInventoryChanged);
	}

	Inventory = nullptr;

	Super::EndPlay(EndPlayReason);
}

const FWHItemInstanceStatsStruct*
UWHItemInstanceStatsComponent::FindEntry(FGuid InstanceId) const
{
	return Entries.FindByPredicate(
		[InstanceId](const FWHItemInstanceStatsStruct& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});
}

bool UWHItemInstanceStatsComponent::RegisterItemStats(
	FGuid InstanceId,
	const TArray<FWHItemStatRollStruct>& InRolls)
{
	AActor* OwnerActor = GetOwner();

	if (!OwnerActor
		|| !OwnerActor->HasAuthority()
		|| !IsValid(Inventory)
		|| !InstanceId.IsValid())
	{
		return false;
	}

	if (FindEntry(InstanceId))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHItemStats] Duplicate registration rejected. Instance=%s"),
			*InstanceId.ToString());

		return false;
	}

	FGridInventorySlot InventorySlot;

	if (!Inventory->GetSlot(InstanceId, InventorySlot)
		|| !IsValid(InventorySlot.Item.Get())
		|| InventorySlot.EquipmentType == EGridEquipmentSlot::None
		|| InventorySlot.Item->GetMaxStackSize() != 1
		|| InventorySlot.Item->GetQuantity() != 1)
	{
		return false;
	}

	// 유효하지 않은 태그와 중복 태그를 거부합니다.
	TSet<FGameplayTag> SeenTags;

	for (const FWHItemStatRollStruct& Roll : InRolls)
	{
		if (!Roll.StatTag.IsValid() || SeenTags.Contains(Roll.StatTag))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("[WHItemStats] Invalid or duplicate stat tag. Instance=%s"),
				*InstanceId.ToString());

			return false;
		}

		SeenTags.Add(Roll.StatTag);
	}

	FWHItemInstanceStatsStruct NewEntry;
	NewEntry.InstanceId = InstanceId;
	NewEntry.DefinitionId = InventorySlot.Item->GetDefinitionId();
	NewEntry.Rolls = InRolls;

	Entries.Add(MoveTemp(NewEntry));

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHItemStats] Registered Instance=%s StatCount=%d"),
		*InstanceId.ToString(),
		InRolls.Num());

	// 기록을 모두 넣은 뒤 완료 알림을 보냅니다.
	NotifyServerStatsChanged();

	return true;
}

bool UWHItemInstanceStatsComponent::TryGetItemStats(
	FGuid InstanceId,
	FWHItemInstanceStatsStruct& OutStats) const
{
	OutStats = FWHItemInstanceStatsStruct();

	if (!InstanceId.IsValid() || !IsValid(Inventory))
	{
		return false;
	}

	FGridInventorySlot InventorySlot;

	if (!Inventory->GetSlot(InstanceId, InventorySlot)
		|| !IsValid(InventorySlot.Item.Get()))
	{
		return false;
	}

	const FWHItemInstanceStatsStruct* Entry = FindEntry(InstanceId);

	if (!Entry
		|| Entry->DefinitionId != InventorySlot.Item->GetDefinitionId())
	{
		return false;
	}

	OutStats = *Entry;
	return true;
}

bool UWHItemInstanceStatsComponent::TryGetStatBonus(
	FGuid InstanceId,
	FGameplayTag StatTag,
	int32& OutBonus) const
{
	OutBonus = 0;

	if (!StatTag.IsValid())
	{
		return false;
	}

	FWHItemInstanceStatsStruct ItemStats;

	if (!TryGetItemStats(InstanceId, ItemStats))
	{
		return false;
	}

	for (const FWHItemStatRollStruct& Roll : ItemStats.Rolls)
	{
		if (Roll.StatTag == StatTag)
		{
			OutBonus = Roll.Bonus;
			return true;
		}
	}

	return false;
}

void UWHItemInstanceStatsComponent::HandleInventoryChanged()
{
	AActor* OwnerActor = GetOwner();

	if (!OwnerActor || !IsValid(Inventory))
	{
		return;
	}

	if (!OwnerActor->HasAuthority())
	{
		// 옵션이 먼저 복제되고 인벤토리가 나중에 도착해도 다시 조회합니다.
		// 클라이언트는 서버에서 받은 기록을 임의로 삭제하지 않습니다.
		OnItemStatsChanged.Broadcast();
		return;
	}

	TSet<FGuid> ExistingInstanceIds;

	for (const FGridInventorySlot& InventorySlot : Inventory->GetSlotsView())
	{
		ExistingInstanceIds.Add(InventorySlot.InstanceId);
	}

	const int32 RemovedCount = Entries.RemoveAll(
		[&ExistingInstanceIds](const FWHItemInstanceStatsStruct& Entry)
		{
			return !ExistingInstanceIds.Contains(Entry.InstanceId);
		});

	if (RemovedCount > 0)
	{
		NotifyServerStatsChanged();
	}
}

void UWHItemInstanceStatsComponent::NotifyServerStatsChanged()
{
	AActor* OwnerActor = GetOwner();

	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	OwnerActor->FlushNetDormancy();
	OwnerActor->ForceNetUpdate();

	OnItemStatsChanged.Broadcast();
}

void UWHItemInstanceStatsComponent::OnRep_Entries()
{
	// 인벤토리가 먼저 복제되고 옵션이 나중에 도착하는 경우도 처리합니다.
	OnItemStatsChanged.Broadcast();
}