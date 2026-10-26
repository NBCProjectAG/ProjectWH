//WHItemInstanceStatsComponent.cpp

#include "WHItemInstanceStatsComponent.h"

#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

#include "Engine/DataTable.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"

namespace WHItemStatsCreation
{
	const FWHItemDefinitionRowStruct* FindValidEquipmentRow(
		const UGridInventoryComponent* InventoryComponent,
		FName DefinitionId)
	{
		if (!IsValid(InventoryComponent)
			|| !InventoryComponent->ItemDefinitions
			|| DefinitionId.IsNone())
		{
			return nullptr;
		}

		const FWHItemDefinitionRowStruct* ItemRow =
			InventoryComponent->ItemDefinitions
				->FindRow<FWHItemDefinitionRowStruct>(
					DefinitionId,
					TEXT("EquipmentStatsCreation"));

		if (!ItemRow
			|| ItemRow->EquipmentType == EGridEquipmentSlot::None
			|| ItemRow->MaxStackSize != 1)
		{
			return nullptr;
		}

		TSet<FGameplayTag> SeenTags;

		for (const FWHItemStatDefinitionStruct& Stat
			: ItemRow->EquipmentStats)
		{
			// RandRange에서 사용하는 범위 크기가 넘치지 않게 검사합니다.
			const int64 RangeSize =
				static_cast<int64>(Stat.MaxBonus)
				- static_cast<int64>(Stat.MinBonus)
				+ 1;

			if (!Stat.StatTag.IsValid()
				|| SeenTags.Contains(Stat.StatTag)
				|| !FMath::IsFinite(Stat.BaseValue)
				|| Stat.MinBonus > Stat.MaxBonus
				|| RangeSize > static_cast<int64>(MAX_int32))
			{
				UE_LOG(
					LogTemp,
					Error,
					TEXT("[WHItemStats] Invalid EquipmentStats. Item=%s Tag=%s"),
					*DefinitionId.ToString(),
					*Stat.StatTag.ToString());

				return nullptr;
			}

			SeenTags.Add(Stat.StatTag);
		}

		return ItemRow;
	}
}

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

bool UWHItemInstanceStatsComponent::TryGenerateEquipmentRolls(
	FName DefinitionId,
	FRandomStream& RandomStream,
	TArray<FWHItemStatRollStruct>& OutRolls) const
{
	OutRolls.Reset();

	const AActor* OwnerActor = GetOwner();

	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		WHItemStatsCreation::FindValidEquipmentRow(
			Inventory.Get(),
			DefinitionId);

	if (!ItemRow)
	{
		return false;
	}

	OutRolls.Reserve(ItemRow->EquipmentStats.Num());

	for (const FWHItemStatDefinitionStruct& Stat
		: ItemRow->EquipmentStats)
	{
		FWHItemStatRollStruct& Roll =
			OutRolls.AddDefaulted_GetRef();

		Roll.StatTag = Stat.StatTag;
		Roll.Bonus = RandomStream.RandRange(
			Stat.MinBonus,
			Stat.MaxBonus);

		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHItemStats] Rolled Item=%s Tag=%s Bonus=%d"),
			*DefinitionId.ToString(),
			*Roll.StatTag.ToString(),
			Roll.Bonus);
	}

	return true;
}

bool UWHItemInstanceStatsComponent::TryAddEquipmentWithRolls(
	FName DefinitionId,
	const TArray<FWHItemStatRollStruct>& InRolls,
	FGuid& OutInstanceId)
{
	OutInstanceId = FGuid();

	AActor* OwnerActor = GetOwner();

	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		WHItemStatsCreation::FindValidEquipmentRow(
			Inventory.Get(),
			DefinitionId);

	if (!ItemRow)
	{
		return false;
	}

		// 아이템이 필요한 태그 전달.
		// 인벤트리를 갱신하기 전 검사.
	if (InRolls.Num() != ItemRow->EquipmentStats.Num())
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHItemStats] Stat count mismatch. Item=%s"),
			*DefinitionId.ToString());

		return false;
	}

	TSet<FGameplayTag> ExpectedTags;

	for (const FWHItemStatDefinitionStruct& Stat
		: ItemRow->EquipmentStats)
	{
		ExpectedTags.Add(Stat.StatTag);
	}

	TSet<FGameplayTag> ReceivedTags;

	for (const FWHItemStatRollStruct& Roll : InRolls)
	{
		if (!Roll.StatTag.IsValid()
			|| !ExpectedTags.Contains(Roll.StatTag)
			|| ReceivedTags.Contains(Roll.StatTag))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("[WHItemStats] Stat tag mismatch. Item=%s Tag=%s"),
				*DefinitionId.ToString(),
				*Roll.StatTag.ToString());

			return false;
		}

		ReceivedTags.Add(Roll.StatTag);
	}

		// AddItem내의 갱신 통지에 부르는 원래 데이터가 변해도 보존.
	const TArray<FWHItemStatRollStruct> RollsToRegister = InRolls;

	const FGridAddResult Result =
		Inventory->AddItem(DefinitionId, 1);

	if (Result.Added != 1)
	{
			// 비어있지 않은 경우. 부르지 않은 원래 확정된 옵션은 갱신 안 함.
		return false;
	}

		// MaxStackSize=1 의 장비를 1개만 추가.
		// 성공했을 때에는, 플러그인이 새로운 아이디를 1개 반송할 필요가 있음.
	checkf(
		Result.CreatedInstanceIds.Num() == 1,
		TEXT("AddItem must return one CreatedInstanceId for one equipment item."));

	const FGuid NewInstanceId = Result.CreatedInstanceIds[0];

	if (!RegisterItemStats(NewInstanceId, RollsToRegister))
	{
			// 옵션을 접속못하는 장비를 남기지 않기 위해, 추가를 제거.
		const EGridInventoryResult RemoveResult =
			Inventory->RemoveItem(NewInstanceId, 1);

		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHItemStats] Registration failed. Item=%s Instance=%s RollbackResult=%d"),
			*DefinitionId.ToString(),
			*NewInstanceId.ToString(),
			static_cast<int32>(RemoveResult));

		return false;
	}

	OutInstanceId = NewInstanceId;
	return true;
}

TArray<FWHItemStatDisplayStruct>
UWHItemInstanceStatsComponent::GetStatDisplay(FGuid InstanceId) const
{
	TArray<FWHItemStatDisplayStruct> Result;

	if (!IsValid(Inventory)
		|| !Inventory->ItemDefinitions
		|| !InstanceId.IsValid())
	{
		return Result;
	}

	FGridInventorySlot InventorySlot;

	if (!Inventory->GetSlot(InstanceId, InventorySlot)
		|| !IsValid(InventorySlot.Item.Get()))
	{
		return Result;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			InventorySlot.Item->GetDefinitionId(),
			TEXT("ItemStatDisplay"));

	if (!ItemRow || ItemRow->EquipmentType == EGridEquipmentSlot::None)
	{
		return Result;
	}

	FWHItemInstanceStatsStruct ItemStats;
	const bool bHasRecord = TryGetItemStats(InstanceId, ItemStats);

	Result.Reserve(ItemRow->EquipmentStats.Num());

	for (const FWHItemStatDefinitionStruct& Stat : ItemRow->EquipmentStats)
	{
		FWHItemStatDisplayStruct Display;
		Display.StatTag = Stat.StatTag;
		Display.DisplayName = Stat.DisplayName.IsEmpty()
			? FText::FromName(Stat.StatTag.GetTagName())
			: Stat.DisplayName;
		Display.BaseValue = Stat.BaseValue;
		const bool bPercent = Stat.StatTag.GetTagName() == FName(TEXT("Data.Equipment.MoveSpeed"));
		const FText BaseText = bPercent
			? FText::Format(NSLOCTEXT("WHItemStats", "PercentStatValue", "{0}%"), FText::AsNumber(Display.BaseValue))
			: FText::AsNumber(Display.BaseValue);

		const FWHItemStatRollStruct* SavedRoll = bHasRecord
			? ItemStats.Rolls.FindByPredicate(
				[&Stat](const FWHItemStatRollStruct& Roll)
				{
					return Roll.StatTag == Stat.StatTag;
				})
			: nullptr;

		if (SavedRoll)
		{
			Display.Bonus = SavedRoll->Bonus;
			Display.FinalValue =
				Display.BaseValue + static_cast<float>(Display.Bonus);
			Display.bReady = true;

			// 음수는 AsNumber가 마이너스 기호를 붙이므로 별도 기호가 필요 없습니다.
			const FText Format = Display.Bonus == 0
				? NSLOCTEXT("WHItemStats", "BaseStatOnly", "{0} {1}")
				: Display.Bonus > 0
				? NSLOCTEXT("WHItemStats", "PositiveStat", "{0} {1} + {2}")
				: NSLOCTEXT("WHItemStats", "NegativeStat", "{0} {1} {2}");

			Display.Text = FText::Format(
				Format,
				Display.DisplayName,
				BaseText,
				bPercent
					? FText::Format(NSLOCTEXT("WHItemStats", "PercentStatValue", "{0}%"), FText::AsNumber(Display.Bonus))
					: FText::AsNumber(Display.Bonus));
		}
		else
		{
			// 복제 대기 또는 기록 누락을 정상적인 +0으로 표시하지 않습니다.
			Display.Text = FText::Format(
				NSLOCTEXT(
					"WHItemStats",
					"StatNotReady",
					"{0} {1}(옵션 미확인)"),
				Display.DisplayName,
				BaseText);
		}

		Result.Add(MoveTemp(Display));
	}

	return Result;
}

void UWHItemInstanceStatsComponent::SaveRunState(FWHRunSavePlayerStruct& OutState) const
{
	OutState.ItemStats = Entries;
}

void UWHItemInstanceStatsComponent::LoadRunState(const FWHRunSavePlayerStruct& InState)
{
	for (const FWHItemInstanceStatsStruct& Saved : InState.ItemStats)
	{
		// 인벤토리에서 빠진 장비(정의가 사라진 아이템 등)는 RegisterItemStats가 거른다
		RegisterItemStats(Saved.InstanceId, Saved.Rolls);
	}
}
