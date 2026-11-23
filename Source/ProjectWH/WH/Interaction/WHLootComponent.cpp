#include "WHLootComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GridInventoryComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "Engine/DataTable.h"
#include "Misc/Crc.h"
#include "Templates/UnrealTemplate.h"

#include "WHTreasureChest.h"
#include "WH/Item/Actors/WHRelicOrb.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/Relic/WHItemRelicEffectFragment.h"
#include "WH/Item/Types/WHItemCategoryType.h"

namespace
{
	constexpr float AutoLootCheckInterval = 0.25f;

	FGameplayTag GetDeadTag()
	{
		return FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	}

	bool IsActorDead(const AActor* Actor)
	{
		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor);
		const FGameplayTag DeadTag = GetDeadTag();
		return ASC && DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag);
	}

	float GetPickOneTotalWeight(const TArray<FWHLootEntryStruct>& Entries)
	{
		float Total = 0.0f;
		for (const FWHLootEntryStruct& Entry : Entries)
		{
			Total += Entry.DropChance;
		}
		return Total;
	}
}

UWHLootComponent::UWHLootComponent()
{
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHLoot", "Loot", "루팅");
	RelicOrbClass = AWHRelicOrb::StaticClass();
}

void UWHLootComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHLootComponent, bLootable);
	DOREPLIFETIME(UWHLootComponent, FinishedLooters);
	DOREPLIFETIME(UWHLootComponent, bAllLooted);
	DOREPLIFETIME(UWHLootComponent, bLootSuppressed);
}

void UWHLootComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	if (bUseRunSeed)
	{
		if (AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>())
		{
			SeedContentIndex = GS->ClaimContentIndex(TEXT("SeededLoot"));
		}
	}

	if (bLootableFromStart)
	{
		BecomeLootable();
		return;
	}

	// 주인의 사망 태그로 루팅 시작 (몬스터 C++을 건드리지 않기 위해 태그만 본다)
	if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
	{
		const FGameplayTag DeadTag = GetDeadTag();
		if (DeadTag.IsValid())
		{
			DeadTagHandle = ASC->RegisterGameplayTagEvent(DeadTag, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &UWHLootComponent::HandleOwnerDeadTagChanged);
		}
	}

	if (IsActorDead(GetOwner()))
	{
		BecomeLootable();
	}
}

void UWHLootComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DeadTagHandle.IsValid())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
		{
			ASC->RegisterGameplayTagEvent(GetDeadTag(), EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
		}
		DeadTagHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoLootTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UWHLootComponent::HandleOwnerDeadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		BecomeLootable();
	}
}

void UWHLootComponent::BecomeLootable()
{
	if (bLootable || bLootSuppressed)
	{
		return;
	}
	bLootable = true;
	GetOwner()->ForceNetUpdate();

	// 자동 루팅을 안 해도(AutoLootRadius 0) 돌린다: 덜 가져간 사람이 나가거나 죽어서 전원 완료가 되는 경우를 여기서 잡는다
	GetWorld()->GetTimerManager().SetTimer(AutoLootTimerHandle, this, &UWHLootComponent::TickAutoLoot, AutoLootCheckInterval, true);
}

bool UWHLootComponent::CanInteract(const APawn* Instigator) const
{
	const APlayerState* PS = Instigator ? Instigator->GetPlayerState() : nullptr;
	return !bLootSuppressed && bLootable && PS && !FinishedLooters.Contains(PS);
}

void UWHLootComponent::SetLootSuppressed(bool bSuppressed)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	bLootSuppressed = bSuppressed;
	if (bSuppressed)
	{
		bLootable = false;
		if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(AutoLootTimerHandle);
	}
	GetOwner()->ForceNetUpdate();
}

bool UWHLootComponent::ActivateLootFromProfile(const FDataTableRowHandle& InProfile)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bLootSuppressed || bLootable
		|| bAllLooted || !PendingLoot.IsEmpty() || !FinishedLooters.IsEmpty()) return false;
	const FDataTableRowHandle Previous = LootProfile;
	LootProfile = InProfile;
	FWHLootTableRowStruct Resolved;
	if (!TryResolveLootProfile(Resolved))
	{
		LootProfile = Previous;
		return false;
	}
	BecomeLootable();
	return bLootable;
}

void UWHLootComponent::Interact(APawn* Instigator)
{
	const bool bCanOpen = CanInteract(Instigator);
	Loot(Instigator, false);
	if (bCanOpen)
	{
		if (AWHTreasureChest* Chest = Cast<AWHTreasureChest>(GetOwner())) Chest->NotifyLootInteracted();
	}
}

bool UWHLootComponent::TryResolveLootProfile(
	FWHLootTableRowStruct& OutProfile) const
{
	OutProfile = FWHLootTableRowStruct();

	if (!LootProfile.DataTable && LootProfile.RowName.IsNone())
	{
			// 기존 상자 등: 테이블을 지정하지 않았으면 기존 설정을 사용.
		OutProfile.Entries = LootTable;

		for (FWHLootEntryStruct& Entry : OutProfile.Entries)
		{
			Entry.MaxCount = FMath::Max(
				Entry.MinCount,
				Entry.MaxCount);
		}

		OutProfile.GoldMin = GoldMin;
		OutProfile.GoldMax = FMath::Max(GoldMin, GoldMax);

			// 아래의 새 DT 검증은 기존 설정에 적용하지 않음.
		return true;
	}
	else
	{
		const UDataTable* ProfileTable = LootProfile.DataTable;

		if (!ProfileTable
			|| LootProfile.RowName.IsNone()
			|| !ProfileTable->GetRowStruct()
			|| !ProfileTable->GetRowStruct()->IsChildOf(
				FWHLootTableRowStruct::StaticStruct()))
		{
			UE_LOG(LogTemp, Error,
				TEXT("[WHLootTable] Invalid profile selection. Owner=%s Row=%s"),
				*GetNameSafe(GetOwner()),
				*LootProfile.RowName.ToString());
			return false;
		}

		const FWHLootTableRowStruct* ProfileRow =
			ProfileTable->FindRow<FWHLootTableRowStruct>(
				LootProfile.RowName,
				TEXT("ResolveLootProfile"),
				false);

		if (!ProfileRow)
		{
			UE_LOG(LogTemp, Error,
				TEXT("[WHLootTable] Row missing. Table=%s Row=%s"),
				*GetNameSafe(ProfileTable),
				*LootProfile.RowName.ToString());
			return false;
		}

			// 이번 보상 생성에 사용할 설정을 복사.
		OutProfile = *ProfileRow;
	}

	if (OutProfile.GoldMin < 0
		|| OutProfile.GoldMax < OutProfile.GoldMin)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[WHLootTable] Invalid gold range. Owner=%s Min=%d Max=%d"),
			*GetNameSafe(GetOwner()),
			OutProfile.GoldMin,
			OutProfile.GoldMax);
		return false;
	}

	TMap<FName, int64> MaxCountsByItem;

	TArray<FWHLootEntryStruct> AllEntries = OutProfile.Entries;
	AllEntries.Append(OutProfile.PickOneEntries);

	for (const FWHLootEntryStruct& Entry : AllEntries)
	{
		if (Entry.ItemId.IsNone()
			|| Entry.MinCount < 1
			|| Entry.MaxCount < Entry.MinCount
			|| !FMath::IsFinite(Entry.DropChance)
			|| Entry.DropChance < 0.0f
			|| Entry.DropChance > 1.0f)
		{
			UE_LOG(LogTemp, Error,
				TEXT("[WHLootTable] Invalid entry. Owner=%s Item=%s"),
				*GetNameSafe(GetOwner()),
				*Entry.ItemId.ToString());
			return false;
		}

			// 같은 ID가 여러 항목에 있어도 누적 수량이 넘치지 않도록 검사.
		int64& MaxTotal = MaxCountsByItem.FindOrAdd(Entry.ItemId);
		MaxTotal += static_cast<int64>(Entry.MaxCount);

		if (MaxTotal > static_cast<int64>(MAX_int32))
		{
			UE_LOG(LogTemp, Error,
				TEXT("[WHLootTable] Item count overflow. Item=%s"),
				*Entry.ItemId.ToString());
			return false;
		}
	}

	if (!OutProfile.PickOneEntries.IsEmpty()
		&& GetPickOneTotalWeight(OutProfile.PickOneEntries) <= 0.0f)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[WHLootTable] PickOneEntries total weight is 0. Owner=%s"),
			*GetNameSafe(GetOwner()));
		return false;
	}

	return true;
}

void UWHLootComponent::Loot(APawn* Looter, bool bAuto)
{
	if (!GetOwner()
	|| !GetOwner()->HasAuthority()
	|| bProcessingLoot
	|| !CanInteract(Looter))
	{
		return;
	}

	// 함수가 끝나거나 중간에 return하면 자동으로 원래 값으로 복구됩니다.
	TGuardValue<bool> ProcessingGuard(bProcessingLoot, true);

	APlayerState* PS = Looter->GetPlayerState();
	UGridInventoryComponent* Inventory = PS->FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHLoot] %s has no GridInventoryComponent on PlayerState"), *GetNameSafe(PS));
		return;
	}
	
	const UDataTable* ItemTable = Inventory->ItemDefinitions.Get();

	if (!ItemTable	|| !ItemTable->GetRowStruct()	|| !ItemTable->GetRowStruct()->IsChildOf(
			FWHItemDefinitionRowStruct::StaticStruct()))
	{
		UE_LOG(LogTemp, Error,	TEXT("[WHLootStats] Invalid item definition table."));
		return;
	}

	UWHItemInstanceStatsComponent* InstanceStats =
		PS->FindComponentByClass<UWHItemInstanceStatsComponent>();
	

	// 개인 루팅: 이 플레이어가 처음 루팅할 때 자기 몫을 굴린다
	TMap<FName, int32>* Items = PendingLoot.Find(PS);
	if (!Items)
	{
		FWHLootTableRowStruct ResolvedProfile;

		if (!TryResolveLootProfile(ResolvedProfile))
		{
			return;
		}

			// 아이템 정의가 없는 보상을 생성하지 않음.
		if (LootProfile.DataTable)
		{
			TArray<FWHLootEntryStruct> AllEntries = ResolvedProfile.Entries;
			AllEntries.Append(ResolvedProfile.PickOneEntries);

			for (const FWHLootEntryStruct& Entry : AllEntries)
			{
				if (!ItemTable->FindRow<FWHItemDefinitionRowStruct>(
					Entry.ItemId,
					TEXT("ValidateLootItem"),
					false))
				{
					UE_LOG(LogTemp, Error,
						TEXT("[WHLootTable] Item definition missing. Owner=%s Item=%s"),
						*GetNameSafe(GetOwner()),
						*Entry.ItemId.ToString());
					return;
				}
			}
		}

		Items = &PendingLoot.Add(PS);

		// 시드 콘텐츠면 (이 상자 순번, 파티 자리)로 고정된 난수 — 누가 먼저 열든 각자 몫은 같다
		AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS);
		const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
		FRandomStream Stream = (SeedContentIndex != INDEX_NONE && GS)
			? GS->MakeRunStream(TEXT("SeededLoot"), SeedContentIndex, WHPS ? WHPS->GetPartySlot() : 0)
			: FRandomStream(FMath::Rand());
		PendingOptionSeeds.Add(PS, Stream.GetInitialSeed());

		const bool bUseDataTable = LootProfile.DataTable != nullptr;

		for (const FWHLootEntryStruct& Entry : ResolvedProfile.Entries)
		{
			// 기존 설정의 빈 ID는 난수를 소비하지 않고 건너뜁니다.
			if (Entry.ItemId.IsNone())
			{
				continue;
			}

			const float ChanceRoll = Stream.FRand();

			// 새 DT는 확률 0에서 지급하지 않습니다.
			// 기존 직접 설정은 이전 비교 방식을 유지합니다.
			const bool bSelected = bUseDataTable
				? ChanceRoll < Entry.DropChance
				: ChanceRoll <= Entry.DropChance;

			if (bSelected)
			{
				Items->FindOrAdd(Entry.ItemId) +=
					Stream.RandRange(Entry.MinCount, Entry.MaxCount);
			}
		}

		// 하나만 지급하는 후보는 비중대로 하나를 고릅니다. 비어 있으면 난수를 소비하지 않습니다.
		if (!ResolvedProfile.PickOneEntries.IsEmpty())
		{
			float WeightRoll = Stream.FRand()
				* GetPickOneTotalWeight(ResolvedProfile.PickOneEntries);

			for (const FWHLootEntryStruct& Entry : ResolvedProfile.PickOneEntries)
			{
				WeightRoll -= Entry.DropChance;

				if (WeightRoll < 0.0f || &Entry == &ResolvedProfile.PickOneEntries.Last())
				{
					Items->FindOrAdd(Entry.ItemId) +=
						Stream.RandRange(Entry.MinCount, Entry.MaxCount);
					break;
				}
			}
		}

		// 골드는 인벤토리 칸을 안 쓰니 굴리자마자 바로 준다
		if (WHPS)
		{
			const int32 RolledGold = Stream.RandRange(
				ResolvedProfile.GoldMin,
				ResolvedProfile.GoldMax);

			WHPS->AddGold(RolledGold);

			if (GetOwner()->IsA<AWHTreasureChest>())
			{
				WHPS->AddStat(EWHStatType::ChestsOpened);
			}

			UE_LOG(LogTemp, Log,
				TEXT("[WHLootTable] Generated Owner=%s Profile=%s ItemKinds=%d Gold=%d"),
				*GetNameSafe(GetOwner()),
				*LootProfile.RowName.ToString(),
				Items->Num(),
				RolledGold);
		}
	}

		FName NotFitItemId;
	// 이번에 떨군 유물 오브 수 (여러 개면 좌우로 번갈아 벌린다)
	int32 RelicOrbsSpawned = 0;

	TMap<FName, FWHLootEquipmentCacheStruct>& EquipmentCache =
		PendingEquipment.FindOrAdd(PS);

	for (auto It = Items->CreateIterator(); It; ++It)
	{
		const FName ItemId = It.Key();
		int32& RemainingCount = It.Value();

		if (RemainingCount <= 0)
		{
			EquipmentCache.Remove(ItemId);
			It.RemoveCurrent();
			continue;
		}

		const FWHItemDefinitionRowStruct* ItemRow =
			ItemTable->FindRow<FWHItemDefinitionRowStruct>(
				ItemId,
				TEXT("LootTransfer"),
				false);

		if (!ItemRow)
		{
			// 보상을 삭제하거나 일반 아이템으로 우회 지급하지 않습니다.
			UE_LOG(LogTemp, Error,
				TEXT("[WHLootStats] Item row missing. Item=%s"),
				*ItemId.ToString());
			continue;
		}

		// DT의 유물 분류와 DA의 유물 Fragment를 함께 확인합니다.
		// 기존 행에 Category가 빠져 있어도 유물 Fragment가 있으면 유물입니다.
		bool bIsRelic =
			ItemRow->Category == EWHItemCategoryType::Relic;

		if (!bIsRelic)
		{
			const UWHItemDefinitionDataAsset* DefinitionAsset =	ItemRow->ItemDefinition.LoadSynchronous();

			if (DefinitionAsset)
			{
				for (const TObjectPtr<UWHItemFragment>& Fragment : DefinitionAsset->Fragments)
				{
					if (Cast<UWHItemRelicEffectFragment>(Fragment.Get()))
					{
						bIsRelic = true;
						break;
					}
				}
			}
		}

		if (bIsRelic)
		{
			// 유물은 이 플레이어만 주울 수 있는 오브로 떨군다. 획득 기록은 주울 때 한다
			while (RemainingCount > 0)
			{
				if (!AWHRelicOrb::SpawnForLooter(RelicOrbClass, Looter, GetOwner()->GetActorLocation(), ItemId, ItemRow->Icon, RelicOrbsSpawned))
				{
					UE_LOG(LogTemp, Error, TEXT("[WHLootRelic] Orb spawn failed; reward retained. Item=%s"), *ItemId.ToString());
					break;
				}
				++RelicOrbsSpawned;
				--RemainingCount;
			}

			UE_LOG(LogTemp, Log, TEXT("[WHLootRelic] Dropped orbs Item=%s Remaining=%d"), *ItemId.ToString(), RemainingCount);
		}
		else if (bInventorySealed)
		{
			// 인벤토리 봉인 중: 장비·소모품은 주지 않고 버린다
			UE_LOG(LogTemp, Log, TEXT("[WHLoot] Inventory sealed; skipped Item=%s Count=%d"), *ItemId.ToString(), RemainingCount);
			RemainingCount = 0;
		}
		else if (ItemRow->EquipmentType == EGridEquipmentSlot::None)
			{
			// 소비 아이템 등은 기존 방식으로 지급합니다.
			const FGridAddResult Result = Inventory->AddItem(ItemId, RemainingCount);

			if (Result.Added > 0)
			{
				if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
				{
					WHPS->RecordItemAcquired(ItemId, Result.Added);
				}
			}

			RemainingCount = Result.Remaining;

			if (RemainingCount > 0)
			{
				if (Result.Result == EGridInventoryResult::NoSpace
					|| Result.Result == EGridInventoryResult::Partial)
				{
					NotFitItemId = ItemId;
				}
				else
				{
					UE_LOG(LogTemp, Warning,
						TEXT("[WHLootStats] Item add failed. Item=%s Result=%d"),
						*ItemId.ToString(),
						static_cast<int32>(Result.Result));
				}
			}
		}
		else
		{
			if (!IsValid(InstanceStats))
			{
				// 수량은 그대로 남겨 다음 루팅 때 다시 시도합니다.
				if (!bAuto)
				{
					UE_LOG(LogTemp, Error,
						TEXT("[WHLootStats] Adapter missing. Item=%s"),
						*ItemId.ToString());
				}
				continue;
			}

			FWHLootEquipmentCacheStruct* Prepared =
				EquipmentCache.Find(ItemId);

			if (!Prepared)
			{
				const int32* OptionSeed = PendingOptionSeeds.Find(PS);

				if (!OptionSeed)
				{
					UE_LOG(LogTemp, Error,
						TEXT("[WHLootStats] Option seed missing. Item=%s"),
						*ItemId.ToString());
					continue;
				}

				// 보상 난수와 별도로, 아이템 종류마다 옵션 난수를 만듭니다.
				// 다른 아이템의 옵션 개수가 달라져도 이 스트림에는 영향이 없습니다.
				uint32 SeedHash = HashCombine(
					GetTypeHash(*OptionSeed),
					FCrc::StrCrc32(TEXT("WHLootEquipmentOptions")));

				SeedHash = HashCombine(
					SeedHash,
					FCrc::StrCrc32(*ItemId.ToString()));

				FRandomStream OptionStream(
					static_cast<int32>(SeedHash & 0x7fffffffu));

				FWHLootEquipmentCacheStruct NewCache;
				NewCache.EquipmentRolls.Reserve(RemainingCount);

				bool bPreparedAll = true;

				for (int32 Index = 0; Index < RemainingCount; ++Index)
				{
					TArray<FWHItemStatRollStruct> Rolls;

					if (!InstanceStats->TryGenerateEquipmentRolls(
						ItemId,
						OptionStream,
						Rolls))
					{
						bPreparedAll = false;
						break;
					}

					NewCache.EquipmentRolls.Add(MoveTemp(Rolls));
				}

				if (!bPreparedAll)
				{
					// 실패한 중간 결과는 저장하지 않습니다.
					// 다음 루팅에서 같은 시드로 준비를 다시 시도합니다.
					if (!bAuto)
					{
						UE_LOG(LogTemp, Warning,
							TEXT("[WHLootStats] Preparation failed; reward retained. Item=%s"),
							*ItemId.ToString());
					}
					continue;
				}

				Prepared = &EquipmentCache.Add(
					ItemId,
					MoveTemp(NewCache));

				UE_LOG(LogTemp, Log,
					TEXT("[WHLootStats] Prepared Item=%s Count=%d"),
					*ItemId.ToString(),
					RemainingCount);
			}

			// 이미 지급한 개수를 제외한 옵션 수와 남은 수량이 같아야 합니다.
			if (Prepared->NextIndex < 0
				|| Prepared->NextIndex > Prepared->EquipmentRolls.Num()
				|| Prepared->EquipmentRolls.Num() - Prepared->NextIndex
					!= RemainingCount)
			{
				UE_LOG(LogTemp, Error,
					TEXT("[WHLootStats] Pending count mismatch. Item=%s"),
					*ItemId.ToString());
				continue;
			}

			while (RemainingCount > 0)
			{
				// 공간 부족과 다른 실패를 구분하기 위해 배치 가능 여부를 확인합니다.
				FGridItemDefinition Definition;

				if (!Inventory->ResolveDefinition(ItemId, Definition))
				{
					UE_LOG(LogTemp, Error,
						TEXT("[WHLootStats] Definition resolution failed. Item=%s"),
						*ItemId.ToString());
					break;
				}

				FIntPoint FreePosition;

				bool bHasSpace =
					Inventory->FindFirstFit(Definition.Size, FreePosition);

				if (!bHasSpace && Definition.bCanRotate)
				{
					bHasSpace = Inventory->FindFirstFit(
						FIntPoint(Definition.Size.Y, Definition.Size.X),
						FreePosition);
				}

				if (!bHasSpace)
				{
					NotFitItemId = ItemId;
					break;
				}

				const TArray<FWHItemStatRollStruct> RollsToAdd =
					Prepared->EquipmentRolls[Prepared->NextIndex];

				FGuid NewInstanceId;

				if (!InstanceStats->TryAddEquipmentWithRolls(
					ItemId,
					RollsToAdd,
					NewInstanceId))
				{
					// 확정 옵션과 남은 수량을 유지합니다.
					// 등록 실패를 무조건 공간 부족으로 알리지 않습니다.
					if (!bAuto)
					{
						UE_LOG(LogTemp, Warning,
							TEXT("[WHLootStats] Equipment add failed; reward retained. Item=%s"),
							*ItemId.ToString());
					}
					break;
				}

				++Prepared->NextIndex;
				--RemainingCount;

				if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
				{
					WHPS->RecordItemAcquired(ItemId, 1);
				}

				UE_LOG(LogTemp, Log,
					TEXT("[WHLootStats] Added Item=%s Instance=%s Remaining=%d"),
					*ItemId.ToString(),
					*NewInstanceId.ToString(),
					RemainingCount);

				for (const FWHItemStatRollStruct& Roll : RollsToAdd)
				{
					UE_LOG(LogTemp, Log,
						TEXT("[WHLootStats] Item=%s Instance=%s Tag=%s Bonus=%d"),
						*ItemId.ToString(),
						*NewInstanceId.ToString(),
						*Roll.StatTag.ToString(),
						Roll.Bonus);
				}
			}
		}

		if (RemainingCount <= 0)
		{
			EquipmentCache.Remove(ItemId);
			It.RemoveCurrent();
		}
	}

	// 골드는 이미 들어갔고 안 들어간 아이템만 남는다. 자동 루팅은 계속 재시도하므로 알림 반복은 PlayerState가 막는다.
	if (!NotFitItemId.IsNone())
	{
		if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
		{
			WHPS->NotifyInventoryFull(NotFitItemId, !bAuto);
		}
	}

	// 다 가져갔으면 이 플레이어에겐 더 이상 대상이 아니다. 인벤토리가 가득 차서 남은 게 있으면 다시 F로 가져갈 수 있다.
	if (Items->Num() == 0)
	{
		PendingLoot.Remove(PS);
		PendingEquipment.Remove(PS);
		PendingOptionSeeds.Remove(PS);
		
		FinishedLooters.Add(PS);
		GetOwner()->ForceNetUpdate();

		if (AreAllPlayersFinished())
		{
			MarkAllLooted();
		}
	}
}

void UWHLootComponent::TickAutoLoot()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const AWHPlayerState* PS = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;
		if (!Pawn || !PS || FinishedLooters.Contains(PS))
		{
			continue;
		}

		const float Dist = FVector::Dist(Pawn->GetActorLocation(), GetOwner()->GetActorLocation()) - GetOwner()->GetSimpleCollisionRadius();
		if (AutoLootRadius > 0.0f && PS->IsAutoLootEnabled() && !IsActorDead(Pawn) && Dist <= AutoLootRadius)
		{
			Loot(Pawn, true);
		}
	}

	// 지금 접속해서 살아 있는 전원이 다 가져갔으면 더 볼 필요 없다 (덜 가져간 사람이 나가거나 죽어서 끝난 경우도 여기서 잡힌다)
	if (AreAllPlayersFinished())
	{
		GetWorld()->GetTimerManager().ClearTimer(AutoLootTimerHandle);
		MarkAllLooted();
	}
}

bool UWHLootComponent::AreAllPlayersFinished() const
{
	bool bAnyPlayer = false;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const AWHPlayerState* PS = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;
		// 죽은 플레이어는 기다리지 않는다 (부활해도 이미 끝난 시체는 못 가져감)
		if (!Pawn || !PS || IsActorDead(Pawn))
		{
			continue;
		}
		if (!FinishedLooters.Contains(PS))
		{
			return false;
		}
		bAnyPlayer = true;
	}

	return bAnyPlayer;
}

void UWHLootComponent::MarkAllLooted()
{
	if (bAllLooted)
	{
		return;
	}
	bAllLooted = true;
	GetOwner()->ForceNetUpdate();

	// OnRep은 서버에서 안 불리므로 직접 호출 (몬스터 bIsDead와 같은 방식)
	OnRep_AllLooted();
}

void UWHLootComponent::OnRep_AllLooted()
{
	if (!bAllLooted)
	{
		return;
	}

	// GMR은 머신 로컬이라 OnRep(클라)과 MarkAllLooted(서버) 양쪽에서 발행된다
	FWHLootAllLootedMessageStruct Message;
	Message.LootOwner = GetOwner();
	WHMessageTags::Broadcast(this, WHMessageTags::Loot_AllLooted, Message);
}
