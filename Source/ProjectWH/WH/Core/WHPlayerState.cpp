#include "WHPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GridInventoryComponent.h"
#include "WHGameMode.h"
#include "WH/Tutorial/WHTutorialGameMode.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Interaction/WHMerchantComponent.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Record/WHRecordTypes.h"
#include "WH/Record/WHRecordSubsystem.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"
#include "WH/Item/Components/WHQuickSlotComponent.h"
#include "AbilitySystemComponent.h"

AWHPlayerState::AWHPlayerState()
{
	RunStats.SetNumZeroed(WHStats::Num);
}

void AWHPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHPlayerState, PickedAugmentHistory, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, SkillAugmentOrder, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, bAutoLootEnabled, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, Gold, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, RunStats, COND_OwnerOnly);
	DOREPLIFETIME(AWHPlayerState, StartingElement);
}

void AWHPlayerState::Server_SetAutoLootEnabled_Implementation(bool bEnabled)
{
	bAutoLootEnabled = bEnabled;
}

void AWHPlayerState::AddPickedAugment(FName NodeID, bool bStartingElement, bool bDevApplied)
{
	if (!HasAuthority())
	{
		return;
	}
	SkillAugmentOrder.Add(NodeID);
	if (bDevApplied)
	{
		OnPickedAugmentsChanged.Broadcast();
		return;
	}
	PickedAugmentHistory.Add(NodeID);
	OnPickedAugmentsChanged.Broadcast();
	if (!bStartingElement)
	{
		ChosenAugments.Add(NodeID);
		AddStat(EWHStatType::AugmentsAcquired);
	}
}

void AWHPlayerState::ClearSkillAugmentOrder()
{
	if (HasAuthority())
	{
		SkillAugmentOrder.Reset();
		OnPickedAugmentsChanged.Broadcast();
	}
}

void AWHPlayerState::AddStat(EWHStatType Type, int64 Amount)
{
	if (HasAuthority() && Amount != 0 && RunStats.IsValidIndex(static_cast<int32>(Type)))
	{
		RunStats[static_cast<int32>(Type)] += Amount;
	}
}

void AWHPlayerState::MaxStat(EWHStatType Type, int64 Value)
{
	if (HasAuthority() && RunStats.IsValidIndex(static_cast<int32>(Type)))
	{
		int64& Current = RunStats[static_cast<int32>(Type)];
		Current = FMath::Max(Current, Value);
	}
}

void AWHPlayerState::SetStat(EWHStatType Type, int64 Value)
{
	if (HasAuthority() && RunStats.IsValidIndex(static_cast<int32>(Type)))
	{
		RunStats[static_cast<int32>(Type)] = Value;
	}
}

int64 AWHPlayerState::GetStat(EWHStatType Type) const
{
	return RunStats.IsValidIndex(static_cast<int32>(Type)) ? RunStats[static_cast<int32>(Type)] : 0;
}

EWHItemCategoryType AWHPlayerState::FindItemCategory(FName ItemId) const
{
	const UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>();
	const UDataTable* Table = Inventory ? Inventory->ItemDefinitions.Get() : nullptr;
	if (!Table || !Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FWHItemDefinitionRowStruct::StaticStruct()))
	{
		return EWHItemCategoryType::None;
	}
	const FWHItemDefinitionRowStruct* Row = Table->FindRow<FWHItemDefinitionRowStruct>(ItemId, TEXT("WHRecord"), false);
	return Row ? Row->Category : EWHItemCategoryType::None;
}

void AWHPlayerState::RecordItemAcquired(FName ItemId, int32 Count)
{
	if (!HasAuthority() || Count <= 0)
	{
		return;
	}
	AcquiredItems.FindOrAdd(ItemId) += Count;
	if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		Tutorial->NotifyTutorialRelicAcquired(ItemId);
	}

	switch (FindItemCategory(ItemId))
	{
	case EWHItemCategoryType::Relic:      AddStat(EWHStatType::RelicsAcquired, Count); break;
	case EWHItemCategoryType::Equipment:  AddStat(EWHStatType::EquipmentAcquired, Count); break;
	case EWHItemCategoryType::Consumable: AddStat(EWHStatType::ConsumablesAcquired, Count); break;
	default: break;
	}
}

void AWHPlayerState::RecordItemTraded(FName ItemId, int32 Count, bool bBought)
{
	if (!HasAuthority() || Count <= 0)
	{
		return;
	}
	switch (FindItemCategory(ItemId))
	{
	case EWHItemCategoryType::Relic:      AddStat(bBought ? EWHStatType::RelicsBought : EWHStatType::RelicsSold, Count); break;
	case EWHItemCategoryType::Equipment:  AddStat(bBought ? EWHStatType::EquipmentBought : EWHStatType::EquipmentSold, Count); break;
	case EWHItemCategoryType::Consumable: AddStat(bBought ? EWHStatType::ConsumablesBought : EWHStatType::ConsumablesSold, Count); break;
	default: break;
	}
}

void AWHPlayerState::RecordMonsterKill(const FGameplayTag& Species, bool bBoss)
{
	if (!HasAuthority())
	{
		return;
	}
	AddStat(EWHStatType::MonstersKilled);
	if (bBoss)
	{
		AddStat(EWHStatType::BossesKilled);
	}
	if (Species.IsValid())
	{
		MonsterKills.FindOrAdd(Species) += 1;
	}
}

void AWHPlayerState::RecordDeath()
{
	if (!HasAuthority())
	{
		return;
	}
	AddStat(EWHStatType::Deaths);
	DeathCauses.Add(LastDamagerSpecies);
}

void AWHPlayerState::SetStartingElement(FName InElement)
{
	if (HasAuthority())
	{
		StartingElement = InElement;
		OnRep_StartingElement();  // 리슨/스탠드얼론 호스트 화면
	}
}

void AWHPlayerState::OnRep_PickedAugmentHistory()
{
	OnPickedAugmentsChanged.Broadcast();
}

void AWHPlayerState::OnRep_StartingElement()
{
	if (AWHCharacter* Character = GetPawn<AWHCharacter>())
	{
		Character->RefreshElementVisuals();
	}
}

void AWHPlayerState::FillRunResult(FWHPlayerRunResultStruct& OutResult) const
{
	OutResult.PlayerName = GetPlayerName();
	OutResult.PartySlot = PartySlot;
	OutResult.Element = StartingElement;
	OutResult.Stats = RunStats;
	for (const TPair<FName, int32>& Item : AcquiredItems)
	{
		OutResult.AcquiredItems.Add({ Item.Key, Item.Value });
	}
	OutResult.ChosenAugments = ChosenAugments;
	OutResult.AppliedAugments = PickedAugmentHistory;
	for (const TPair<FGameplayTag, int32>& Kill : MonsterKills)
	{
		OutResult.MonsterKills.Add({ Kill.Key, Kill.Value });
	}
	OutResult.DeathCauses = DeathCauses;
}

void AWHPlayerState::OnRep_RunStats()
{
	if (UWHRecordSubsystem* Records = UWHRecordSubsystem::Get(this))
	{
		Records->UpdateRunInProgress(this);
	}
}

void AWHPlayerState::AddGold(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0)
	{
		return;
	}
	Gold += Amount;
	AddStat(EWHStatType::GoldEarned, Amount);
	BroadcastGoldChanged();
}

bool AWHPlayerState::SpendGold(int32 Amount)
{
	if (!HasAuthority() || Amount < 0 || Gold < Amount)
	{
		return false;
	}
	Gold -= Amount;
	BroadcastGoldChanged();
	return true;
}

void AWHPlayerState::OnRep_Gold()
{
	BroadcastGoldChanged();
}

void AWHPlayerState::BroadcastGoldChanged()
{
	// GMR은 머신 로컬: 이 골드의 주인이 조종하는 머신에서만 UI에 알린다 (서버에선 리슨/스탠드얼론 호스트일 때만)
	const APlayerController* PC = GetPlayerController();
	if (PC && PC->IsLocalController())
	{
		FWHGoldChangedMessageStruct Message;
		Message.Gold = Gold;
		WHMessageTags::Broadcast(this, WHMessageTags::Gold_Changed, Message);
	}
}

void AWHPlayerState::Server_BuyFromMerchant_Implementation(UWHMerchantComponent* Merchant, int32 OfferIndex)
{
	if (IsValid(Merchant))
	{
		Merchant->Buy(this, OfferIndex);
	}
}

void AWHPlayerState::Server_SellToMerchant_Implementation(UWHMerchantComponent* Merchant, FGuid ItemInstanceId, int32 Count)
{
	if (IsValid(Merchant))
	{
		Merchant->Sell(this, ItemInstanceId, Count);
	}
}

void AWHPlayerState::Server_VotePortal_Implementation(bool bAgree)
{
	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyPortalVote(this, bAgree);
	}
}

void AWHPlayerState::Client_OpenMerchant_Implementation(UWHMerchantComponent* Merchant)
{
	FWHMerchantOpenedMessageStruct Message;
	Message.Merchant = Merchant;
	WHMessageTags::Broadcast(this, WHMessageTags::Merchant_Opened, Message);
}

void AWHPlayerState::Client_NotifyGoldNotEnough_Implementation(int32 Required)
{
	FWHGoldNotEnoughMessageStruct Message;
	Message.Gold = Gold;
	Message.Required = Required;
	WHMessageTags::Broadcast(this, WHMessageTags::Gold_NotEnough, Message);
}

void AWHPlayerState::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		if (UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>())
		{
			Inventory->OnInventoryChanged.AddDynamic(this, &AWHPlayerState::HandleInventoryChanged);
		}
	}
}

int32 AWHPlayerState::CountFreeInventoryCells() const
{
	const UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory)
	{
		return 0;
	}
	const FIntPoint Size = Inventory->GetGridSize();
	int32 Free = 0;
	for (int32 Y = 0; Y < Size.Y; ++Y)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			Free += Inventory->GetItemAt(FIntPoint(X, Y)).IsValid() ? 0 : 1;
		}
	}
	return Free;
}

void AWHPlayerState::HandleInventoryChanged()
{
	// 루팅으로 스택만 늘어난 건 빈칸이 안 늘어서 무시된다. 버리기/사용/장착/판매로 칸이 비면 다시 알릴 수 있다.
	if (bInventoryFullNotified && CountFreeInventoryCells() > FreeCellsAtFullNotify)
	{
		bInventoryFullNotified = false;
	}
}

void AWHPlayerState::NotifyInventoryFull(FName ItemId, bool bForce)
{
	if (!HasAuthority() || (!bForce && bInventoryFullNotified))
	{
		return;
	}
	bInventoryFullNotified = true;
	FreeCellsAtFullNotify = CountFreeInventoryCells();
	UE_LOG(LogTemp, Log, TEXT("[WHInventory] %s inventory full (%s, force=%d)"), *GetPlayerName(), *ItemId.ToString(), bForce);
	Client_NotifyInventoryFull(ItemId);
}

void AWHPlayerState::Client_NotifyInventoryFull_Implementation(FName ItemId)
{
	FWHInventoryFullMessageStruct Message;
	Message.ItemId = ItemId;
	WHMessageTags::Broadcast(this, WHMessageTags::Inventory_Full, Message);
}

void AWHPlayerState::SaveRunState(FWHRunSavePlayerStruct& OutState) const
{
	OutState.HeroId = HeroId;
	OutState.StartingElement = StartingElement;
	OutState.PickedAugments = PickedAugmentHistory;
	OutState.Gold = Gold;
	FillRunResult(OutState.Record);

	if (const AWHCharacter* Character = GetPawn<AWHCharacter>())
	{
		const UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
		OutState.Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
		OutState.Mana = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetManaAttribute());
	}

	if (const UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>())
	{
		OutState.InventorySlots = Inventory->ExportSlots();
	}
	if (const UWHItemInstanceStatsComponent* ItemStats = FindComponentByClass<UWHItemInstanceStatsComponent>())
	{
		ItemStats->SaveRunState(OutState);
	}
	if (const UWHRelicComponent* Relics = FindComponentByClass<UWHRelicComponent>())
	{
		Relics->SaveRunState(OutState);
	}
	const APlayerController* PC = GetPlayerController();
	if (const UWHQuickSlotComponent* QuickSlots = PC ? PC->FindComponentByClass<UWHQuickSlotComponent>() : nullptr)
	{
		QuickSlots->SaveRunState(OutState);
	}
}

void AWHPlayerState::LoadRunState(const FWHRunSavePlayerStruct& InState)
{
	if (!HasAuthority())
	{
		return;
	}

	Gold = InState.Gold;
	BroadcastGoldChanged();

	// 인벤토리를 먼저: 장비 능력치·퀵슬롯이 InstanceId/아이템으로 거기에 붙는다
	if (UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>())
	{
		Inventory->ImportSlots(InState.InventorySlots);
	}
	if (UWHItemInstanceStatsComponent* ItemStats = FindComponentByClass<UWHItemInstanceStatsComponent>())
	{
		ItemStats->LoadRunState(InState);
	}
	if (UWHRelicComponent* Relics = FindComponentByClass<UWHRelicComponent>())
	{
		Relics->LoadRunState(InState);
	}
	const APlayerController* PC = GetPlayerController();
	if (UWHQuickSlotComponent* QuickSlots = PC ? PC->FindComponentByClass<UWHQuickSlotComponent>() : nullptr)
	{
		QuickSlots->LoadRunState(InState);
	}

	AWHCharacter* Character = GetPawn<AWHCharacter>();
	if (UWHAugmentComponent* Augments = Character ? Character->FindComponentByClass<UWHAugmentComponent>() : nullptr)
	{
		Augments->LoadRunState(InState);
	}

	// 한 판 기록은 증강을 다시 건 뒤에 덮는다 (다시 걸면서 고른 증강 수가 한 번 더 세지므로)
	const FWHPlayerRunResultStruct& Record = InState.Record;
	for (int32 Index = 0; Index < FMath::Min(Record.Stats.Num(), RunStats.Num()); ++Index)
	{
		RunStats[Index] = Record.Stats[Index];
	}
	ChosenAugments = Record.ChosenAugments;
	AcquiredItems.Reset();
	for (const FWHItemCountStruct& Item : Record.AcquiredItems)
	{
		AcquiredItems.Add(Item.ItemId, Item.Count);
	}
	MonsterKills.Reset();
	for (const FWHTagCountStruct& Kill : Record.MonsterKills)
	{
		MonsterKills.Add(Kill.Tag, Kill.Count);
	}
	DeathCauses = Record.DeathCauses;

	if (!Character)
	{
		return;
	}

	// 아이템·유물·증강이 다 걸려 최대값이 정해진 뒤에 현재 값 (최대값을 넘으면 잘린다)
	UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
	if (InState.Health > 0.f)
	{
		ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), InState.Health);
	}
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetManaAttribute(), InState.Mana);
}
