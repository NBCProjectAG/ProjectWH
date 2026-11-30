// WHRelicComponent.cpp

#include "WHRelicComponent.h"
#include "WHRelicRuntimeComponent.h"

#include "Net/UnrealNetwork.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameplayMessageSubsystem.h"

#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Item/Fragments/Relic/WHItemRelicDeathPreventionFragment.h"

#include "GridInventoryComponent.h"

#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/Relic/WHItemRelicEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Tutorial/WHTutorialGameMode.h"

UWHRelicComponent::UWHRelicComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHRelicComponent::BeginPlay()
{
	Super::BeginPlay();

	APlayerState* PlayerState =	Cast<APlayerState>(GetOwner());

	if (!PlayerState)
	{
		return;
	}
	RuntimeEffects = NewObject<UWHRelicRuntimeComponent>(PlayerState);
	RuntimeEffects->RegisterComponent();

	PlayerState->OnPawnSet.AddUniqueDynamic(
		this,
		&ThisClass::HandlePawnSet);
	RuntimeEffects->Synchronize(this);
	if (!PlayerState->HasAuthority()) return;

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		DeathPreventedListenerHandle =
			UGameplayMessageSubsystem::Get(this).RegisterListener(WHMessageTags::Character_DeathPrevented,
				this,	&ThisClass::OnCharacterDeathPrevented);
	}
	
	RefreshOwnedEffects();
}

void UWHRelicComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (RuntimeEffects) RuntimeEffects->ResetRuntime();
	if (DeathPreventedListenerHandle.IsValid() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).UnregisterListener(	DeathPreventedListenerHandle);
	}
	
	if (APlayerState* PlayerState =
		Cast<APlayerState>(GetOwner()))
	{
		PlayerState->OnPawnSet.RemoveDynamic(this,&ThisClass::HandlePawnSet);
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RemoveAllOwnedEffects();
	}

	Super::EndPlay(EndPlayReason);
}


void UWHRelicComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(UWHRelicComponent,Relics,COND_OwnerOnly);
	
	DOREPLIFETIME_CONDITION(
	UWHRelicComponent,
	bBonusRelicSlotUnlocked,
	COND_OwnerOnly);
}

bool UWHRelicComponent::FindRelic(FGuid InstanceId,FWHRelicEntry& OutEntry) const
{
	const FWHRelicEntry* FoundEntry = Relics.FindByPredicate(
		[InstanceId](const FWHRelicEntry& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});

	if (!FoundEntry)
	{
		return false;
	}

	OutEntry = *FoundEntry;
	return true;
}

bool UWHRelicComponent::IsRelicEquipped(FGuid InstanceId) const
{
	FWHRelicEntry Entry;
	return FindRelic(InstanceId, Entry)
		&& IsEntryEquipped(Entry);
}

TArray<FWHRelicEntry> UWHRelicComponent::GetStoredRelics() const
{
	TArray<FWHRelicEntry> StoredRelics;
	StoredRelics.Reserve(Relics.Num());

	for (const FWHRelicEntry& Entry : Relics)
	{
		if (!IsEntryEquipped(Entry))
		{
			StoredRelics.Add(Entry);
		}
	}

	return StoredRelics;
}

int32 UWHRelicComponent::GetFreeStorageCount() const
{
	int32 StoredCount = 0;
	for (const FWHRelicEntry& Entry : Relics)
	{
		if (!IsEntryEquipped(Entry))
		{
			++StoredCount;
		}
	}
	return FMath::Max(0, MaxStoredRelicCount - StoredCount);
}

bool UWHRelicComponent::GetRelicInEquipSlot(
	int32 EquipSlotIndex,
	FWHRelicEntry& OutEntry) const
{
	OutEntry = FWHRelicEntry();

	if (!IsRelicEquipSlotUnlocked(EquipSlotIndex))
	{
		return false;
	}

	const FWHRelicEntry* FoundEntry = Relics.FindByPredicate(
		[EquipSlotIndex](const FWHRelicEntry& Entry)
		{
			return Entry.EquippedSlotIndex == EquipSlotIndex;
		});

	if (!FoundEntry)
	{
		return false;
	}

	OutEntry = *FoundEntry;
	return true;
}

void UWHRelicComponent::ServerEquipRelic_Implementation(
	FGuid InstanceId,
	int32 TargetEquipSlotIndex)
{
	if (!GetOwner()
	|| !GetOwner()->HasAuthority()
	|| !InstanceId.IsValid()
	|| !IsRelicEquipSlotUnlocked(TargetEquipSlotIndex))
	{
		return;
	}

	const int32 RelicIndex = Relics.IndexOfByPredicate(
		[InstanceId](const FWHRelicEntry& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});

	// 다른 플레이어의 유물 등, 보유하지 않은 유물은 거부합니다.
	if (RelicIndex == INDEX_NONE)
	{
		return;
	}

	const FWHRelicEntry& Entry = Relics[RelicIndex];

	// 사용 횟수가 소진된 유물은 착용하지 않습니다.
	if (Entry.RemainingActivations != INDEX_NONE
		&& Entry.RemainingActivations <= 0)
	{
		return;
	}
	
	UGridInventoryComponent* Inventory =
	GetOwner()->FindComponentByClass<UGridInventoryComponent>();

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory && Inventory->ItemDefinitions
		? Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			Entry.DefinitionId,
			TEXT("EquipRelic"),
			false)
		: nullptr;

	if (!ItemRow)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicEquip] Item definition missing. Instance=%s"),
			*InstanceId.ToString());
		return;
	}

		const EWHRelicEquipmentUnlockType UnlockType =
		ItemRow->RelicSettings.EquipmentSlotUnlock;

	// 한 유물에는 해금 기능을 하나만 지정합니다.
	if (ItemRow->RelicSettings.bUnlockBonusSlotOnEquip
		&& UnlockType != EWHRelicEquipmentUnlockType::None)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicEquipmentUnlock] Multiple unlock settings. Item=%s"),
			*Entry.DefinitionId.ToString());
		return;
	}

	if (UnlockType != EWHRelicEquipmentUnlockType::None)
	{
		if (!Inventory)
		{
			return;
		}

		EGridEquipmentSlot TargetEquipmentSlot =
			EGridEquipmentSlot::None;

		// 현재 상태를 복사합니다.
		// 기본 장비칸 및 이전에 해금한 장비칸을 유지합니다.
		FGridEquipmentParts UpdatedParts =
			Inventory->GetEnabledEquipmentParts();

		switch (UnlockType)
		{
		case EWHRelicEquipmentUnlockType::Accessory:
			TargetEquipmentSlot = EGridEquipmentSlot::Accessory;
			UpdatedParts.bEnableAccessorySlot = true;
			break;

		case EWHRelicEquipmentUnlockType::Feet:
			TargetEquipmentSlot = EGridEquipmentSlot::Feet;
			UpdatedParts.bEnableFeetSlot = true;
			break;

		case EWHRelicEquipmentUnlockType::Hands:
			TargetEquipmentSlot = EGridEquipmentSlot::Hands;
			UpdatedParts.bEnableHandsSlot = true;
			break;

		default:
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("[WHRelicEquipmentUnlock] Unsupported unlock type."));
			return;
		}

		// 이미 열려 있으면 유물을 소비하지 않습니다.
		if (Inventory->IsEquipmentSlotEnabled(TargetEquipmentSlot))
		{
			UE_LOG(
				LogTemp,
				Log,
				TEXT("[WHRelicEquipmentUnlock] Already unlocked. Item not consumed. Slot=%d"),
				static_cast<int32>(TargetEquipmentSlot));
			return;
		}

		// ConfigureEquipmentParts에서 변경 알림이 발생할 수 있으므로
		// 필요한 값을 미리 복사하고, 이후에는 Entry 참조를 사용하지 않습니다.
		const FName ConsumedDefinitionId = Entry.DefinitionId;

		// 서버에서 슬롯 해금이 성공한 경우에만 유물을 소비합니다.
		if (!Inventory->ConfigureEquipmentParts(UpdatedParts))
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("[WHRelicEquipmentUnlock] Unlock failed. Item not consumed. Item=%s"),
				*ConsumedDefinitionId.ToString());
			return;
		}

		// 변경 알림 이후에는 이전 배열 인덱스를 사용하지 않고,
		// 인스턴스 ID로 다시 찾아 제거합니다.
		RemoveRelic(InstanceId);

		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHRelicEquipmentUnlock] Unlocked Item=%s Instance=%s Slot=%d"),
			*ConsumedDefinitionId.ToString(),
			*InstanceId.ToString(),
			static_cast<int32>(TargetEquipmentSlot));
		return;
	}
	
	if (ItemRow->RelicSettings.bUnlockBonusSlotOnEquip)
	{
		if (bBonusRelicSlotUnlocked)
		{
			UE_LOG(
				LogTemp,
				Log,
				TEXT("[WHRelicBonusSlot] Already unlocked. Item not consumed."));
			return;
		}

		// RemoveAt 이후 Entry 참조는 무효가 되므로 필요한 값을 복사합니다.
		const FName ConsumedDefinitionId = Entry.DefinitionId;

		// 일반 착용·교체 처리 전에 유물 1개를 소비합니다.
		// 두 상태 변경을 끝낸 뒤 한 번만 알립니다.
		Relics.RemoveAt(RelicIndex);
		bBonusRelicSlotUnlocked = true;

		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHRelicBonusSlot] Unlocked Item=%s Instance=%s EquipSlots=%d"),
			*ConsumedDefinitionId.ToString(),
			*InstanceId.ToString(),
			GetRelicEquipSlotCount());

		BroadcastRelicsChanged();
		return;
	}

	if (Entry.EquippedSlotIndex == TargetEquipSlotIndex)
	{
		return;
	}

	const int32 PreviousEquipSlotIndex =
		IsEntryEquipped(Entry)
		? Entry.EquippedSlotIndex
		: INDEX_NONE;

	const int32 OccupiedRelicIndex = Relics.IndexOfByPredicate(
		[TargetEquipSlotIndex](const FWHRelicEntry& Candidate)
		{
			return Candidate.EquippedSlotIndex == TargetEquipSlotIndex;
		});

	if (OccupiedRelicIndex != INDEX_NONE)
	{
		// 보관함에서 착용하면 기존 유물은 미착용으로 돌아갑니다.
		// 착용 슬롯끼리 이동하면 서로 위치를 교환합니다.
		Relics[OccupiedRelicIndex].EquippedSlotIndex =
			PreviousEquipSlotIndex;
	}

	Relics[RelicIndex].EquippedSlotIndex = TargetEquipSlotIndex;
	const FName EquippedRelicId = Relics[RelicIndex].DefinitionId;

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelicEquip] Equipped Instance=%s EquipSlot=%d"),
		*InstanceId.ToString(),
		TargetEquipSlotIndex);

	// 아래 호출 중 배열이 변경될 수 있으므로 이후에는 Entry를 사용하지 않습니다.
	BroadcastRelicsChanged();
	if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		Tutorial->NotifyTutorialRelicEquipped(EquippedRelicId);
	}
}

void UWHRelicComponent::ServerUnequipRelic_Implementation(
	FGuid InstanceId)
{
	if (!GetOwner()
		|| !GetOwner()->HasAuthority()
		|| !InstanceId.IsValid())
	{
		return;
	}

	const int32 RelicIndex = Relics.IndexOfByPredicate(
		[InstanceId](const FWHRelicEntry& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});

	if (RelicIndex == INDEX_NONE
		|| !IsEntryEquipped(Relics[RelicIndex]))
	{
		return;
	}

	// 보관함(30칸)이 가득 차면 해제할 곳이 없다
	if (GetFreeStorageCount() <= 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHRelicEquip] Storage full; unequip refused. Instance=%s"), *InstanceId.ToString());
		return;
	}

	// 유물 자체와 남은 횟수는 유지합니다.
	Relics[RelicIndex].EquippedSlotIndex = INDEX_NONE;

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelicEquip] Unequipped Instance=%s"),
		*InstanceId.ToString());

	BroadcastRelicsChanged();
}

bool UWHRelicComponent::IsRelicDefinition(
	FName DefinitionId) const
{
	return FindRelicFragment(DefinitionId) != nullptr;
}

int32 UWHRelicComponent::AddRelic(
	FName DefinitionId,
	int32 Count)
{
	if (!GetOwner()
		|| !GetOwner()->HasAuthority()
		|| DefinitionId.IsNone()
		|| Count <= 0)
	{
		return 0;
	}

	const UGridInventoryComponent* Inventory =
		GetOwner()->FindComponentByClass<UGridInventoryComponent>();

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return 0;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				DefinitionId,
				TEXT("AddRelic"));

	if (!ItemRow || !FindRelicFragment(DefinitionId))
	{
		return 0;
	}

	// 보관함(30칸)에 남은 만큼만 넣는다
	const int32 AddCount = FMath::Min(Count, GetFreeStorageCount());

	for (int32 Index = 0; Index < AddCount; ++Index)
	{
		FWHRelicEntry& NewEntry =
			Relics.AddDefaulted_GetRef();

		NewEntry.InstanceId = FGuid::NewGuid();
		NewEntry.DefinitionId = DefinitionId;
		NewEntry.EquippedSlotIndex = INDEX_NONE;

		if (ItemRow->RelicSettings.ConsumptionPolicy
			== EWHRelicConsumptionPolicy::RemoveAfterActivationLimit)
		{
			NewEntry.RemainingActivations =
				ItemRow->RelicSettings.MaxSuccessfulActivations;
		}
		else
		{
			NewEntry.RemainingActivations = INDEX_NONE;
		}
	}

	if (AddCount > 0)
	{
		BroadcastRelicsChanged();
	}

	return AddCount;
}

bool UWHRelicComponent::AddRelicWithState(
	const FWHRelicEntry& InEntry)
{
	if (!GetOwner()
		|| !GetOwner()->HasAuthority()
		|| InEntry.DefinitionId.IsNone()
		|| InEntry.RemainingActivations < INDEX_NONE
		|| InEntry.RemainingActivations == 0
		|| !IsRelicDefinition(InEntry.DefinitionId)
		|| GetFreeStorageCount() <= 0)
	{
		return false;
	}

	// 입력이 기존 배열의 원소여도 안전하도록 먼저 복사합니다.
	FWHRelicEntry RestoredEntry = InEntry;
	RestoredEntry.InstanceId = FGuid::NewGuid();
	RestoredEntry.EquippedSlotIndex = INDEX_NONE;

	Relics.Add(RestoredEntry);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelicDrop] Restored Item=%s Instance=%s Remaining=%d"),
		*RestoredEntry.DefinitionId.ToString(),
		*RestoredEntry.InstanceId.ToString(),
		RestoredEntry.RemainingActivations);

	BroadcastRelicsChanged();
	return true;
}

bool UWHRelicComponent::RemoveRelic(FGuid InstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	const int32 RelicIndex = Relics.IndexOfByPredicate(
		[InstanceId](const FWHRelicEntry& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});

	if (RelicIndex == INDEX_NONE)
	{
		return false;
	}

	Relics.RemoveAt(RelicIndex);
	BroadcastRelicsChanged();

	return true;
}

bool UWHRelicComponent::RecordSuccessfulActivation(
	FGuid InstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	const int32 RelicIndex = Relics.IndexOfByPredicate(
		[InstanceId](const FWHRelicEntry& Entry)
		{
			return Entry.InstanceId == InstanceId;
		});

	if (RelicIndex == INDEX_NONE)
	{
		return false;
	}

	FWHRelicEntry& Entry = Relics[RelicIndex];
	
	// 보관 중인 유물은 발동 기록과 횟수 차감 대상이 아닙니다.
	if (!IsEntryEquipped(Entry))
	{
		return false;
	}

	// -1은 발동 후에도 유지되는 유물이다.
	if (Entry.RemainingActivations == INDEX_NONE)
	{
		return true;
	}

	if (Entry.RemainingActivations <= 0)
	{
		return false;
	}

	--Entry.RemainingActivations;

	if (Entry.RemainingActivations == 0)
	{
		Relics.RemoveAt(RelicIndex);
	}

	BroadcastRelicsChanged();
	return true;
}

void UWHRelicComponent::HandlePawnSet(
	APlayerState* PlayerState,
	APawn* NewPawn,
	APawn* OldPawn)
{
	if (RuntimeEffects)
	{
		RuntimeEffects->ResetRuntime();
		RuntimeEffects->Synchronize(this);
	}
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (IAbilitySystemInterface* OldAbilitySystem =
		Cast<IAbilitySystemInterface>(OldPawn))
	{
		RemoveAllOwnedEffects(
			OldAbilitySystem->GetAbilitySystemComponent());
	}
	else
	{
		RemoveAllOwnedEffects();
	}

	RefreshOwnedEffects();
}

void UWHRelicComponent::RefreshOwnedEffects()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	UAbilitySystemComponent* AbilitySystem =
		GetOwnerAbilitySystem();

	if (!AbilitySystem)
	{
		return;
	}

	TSet<FGuid> EquippedInstanceIds;

	for (const FWHRelicEntry& Entry : Relics)
	{
		const bool bHasActivations =
			Entry.RemainingActivations == INDEX_NONE
			|| Entry.RemainingActivations > 0;

		if (Entry.InstanceId.IsValid()
			&& IsEntryEquipped(Entry)
			&& bHasActivations)
		{
			EquippedInstanceIds.Add(Entry.InstanceId);
		}
	}

	TArray<FGuid> RemovedInstanceIds;

	for (const TPair<FGuid, TArray<FActiveGameplayEffectHandle>>& Pair
		: ActiveEffectsByInstance)
	{
		if (!EquippedInstanceIds.Contains(Pair.Key))
		{
			RemovedInstanceIds.Add(Pair.Key);
		}
	}

	// 해제되거나 사라진 유물의 효과를 먼저 제거합니다.
	for (const FGuid& InstanceId : RemovedInstanceIds)
	{
		RemoveEffectsForInstance(InstanceId, AbilitySystem);
	}

	// 효과 적용 중 발생하는 콜백에 대비해 목록을 복사합니다.
	const TArray<FWHRelicEntry> CurrentRelics = Relics;

	for (const FWHRelicEntry& Entry : CurrentRelics)
	{
		const bool bHasActivations =
			Entry.RemainingActivations == INDEX_NONE
			|| Entry.RemainingActivations > 0;

		if (!Entry.InstanceId.IsValid()
			|| !IsEntryEquipped(Entry)
			|| !bHasActivations
			|| ActiveEffectsByInstance.Contains(Entry.InstanceId))
		{
			continue;
		}

		ApplyOwnedEffectsForRelic(Entry, AbilitySystem);
	}
	if (RuntimeEffects) RuntimeEffects->Synchronize(this);
}

UAbilitySystemComponent*
UWHRelicComponent::GetOwnerAbilitySystem() const
{
	const APlayerState* PlayerState =
		Cast<APlayerState>(GetOwner());

	IAbilitySystemInterface* AbilitySystemOwner =
		PlayerState
		? Cast<IAbilitySystemInterface>(
			PlayerState->GetPawn())
		: nullptr;

	return AbilitySystemOwner
		? AbilitySystemOwner->GetAbilitySystemComponent()
		: nullptr;
}

void UWHRelicComponent::ApplyOwnedEffectsForRelic(
	const FWHRelicEntry& Entry,
	UAbilitySystemComponent* AbilitySystem)
{
	if (!AbilitySystem
	|| !Entry.InstanceId.IsValid()
	|| !GetOwner()
	|| !GetOwner()->HasAuthority())
	{
		return;
	}

	// 복사된 목록이 아니라 현재 서버 상태도 확인합니다.
	FWHRelicEntry CurrentEntry;

	if (!FindRelic(Entry.InstanceId, CurrentEntry)
		|| !IsEntryEquipped(CurrentEntry)
		|| (CurrentEntry.RemainingActivations != INDEX_NONE
			&& CurrentEntry.RemainingActivations <= 0))
	{
		return;
	}

	const UGridInventoryComponent* Inventory =
		GetOwner()->FindComponentByClass<
			UGridInventoryComponent>();

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				Entry.DefinitionId,
				TEXT("ApplyRelicOwnedEffects"));

	const UWHItemRelicEffectFragment* RelicFragment =
		FindRelicFragment(Entry.DefinitionId);

	if (!ItemRow || !RelicFragment)
	{
		return;
	}
	if (ItemRow->RelicSettings.Runtime.bReplaceOwnedEffects)
	{
		// 이전 스킬 계수/행동 제한 GE를 함께 적용하지 않습니다.
		ActiveEffectsByInstance.Add(Entry.InstanceId, TArray<FActiveGameplayEffectHandle>());
		return;
	}

	TArray<FActiveGameplayEffectHandle> AppliedHandles;

	for (const FWHItemEffectSpecStruct& EffectData
		: RelicFragment->WhileOwnedEffects)
	{
		TSubclassOf<UGameplayEffect> EffectClass =
			EffectData.GameplayEffect.LoadSynchronous();

		if (!EffectClass)
		{
			continue;
		}

		FGameplayEffectContextHandle Context =
			AbilitySystem->MakeEffectContext();

		Context.AddSourceObject(this);

		FGameplayEffectSpecHandle SpecHandle =
			AbilitySystem->MakeOutgoingSpec(
				EffectClass,
				EffectData.EffectLevel,
				Context);

		if (!SpecHandle.IsValid())
		{
			continue;
		}

		TMap<FGameplayTag, float> Magnitudes =
			EffectData.SetByCallerMagnitudes;

		for (const TPair<FGameplayTag, float>& Override
			: ItemRow->RelicSettings
				.EffectMagnitudeOverrides)
		{
			Magnitudes.FindOrAdd(Override.Key) =
				Override.Value;
		}

		for (const TPair<FGameplayTag, float>& Magnitude
			: Magnitudes)
		{
			SpecHandle.Data->SetSetByCallerMagnitude(
				Magnitude.Key,
				Magnitude.Value);
		}

		const FActiveGameplayEffectHandle Handle =
			AbilitySystem->ApplyGameplayEffectSpecToSelf(
				*SpecHandle.Data.Get());

		if (Handle.WasSuccessfullyApplied())
		{
			AppliedHandles.Add(Handle);
		}
	}

	ActiveEffectsByInstance.Add(
		Entry.InstanceId,
		MoveTemp(AppliedHandles));

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelic] Applied Item=%s Instance=%s"),
		*Entry.DefinitionId.ToString(),
		*Entry.InstanceId.ToString());
}

void UWHRelicComponent::RemoveEffectsForInstance(
	const FGuid& InstanceId,
	UAbilitySystemComponent* AbilitySystem)
{
	const TArray<FActiveGameplayEffectHandle>* Handles =
		ActiveEffectsByInstance.Find(InstanceId);

	if (!Handles)
	{
		return;
	}

	UAbilitySystemComponent* EffectTarget =
		AbilitySystem
		? AbilitySystem
		: GetOwnerAbilitySystem();

	if (EffectTarget)
	{
		for (const FActiveGameplayEffectHandle& Handle
			: *Handles)
		{
			EffectTarget->RemoveActiveGameplayEffect(Handle);
		}
	}

	ActiveEffectsByInstance.Remove(InstanceId);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelic] Removed Instance=%s"),
		*InstanceId.ToString());
}

void UWHRelicComponent::RemoveAllOwnedEffects(
	UAbilitySystemComponent* AbilitySystem)
{
	TArray<FGuid> InstanceIds;
	ActiveEffectsByInstance.GetKeys(InstanceIds);

	for (const FGuid& InstanceId : InstanceIds)
	{
		RemoveEffectsForInstance(
			InstanceId,
			AbilitySystem);
	}
}

void UWHRelicComponent::OnCharacterDeathPrevented(
	FGameplayTag Channel,
	const FWHRunPlayerMessageStruct& Message)
{
	if (!GetOwner()
		|| !GetOwner()->HasAuthority()
		|| Message.PlayerState != GetOwner())
	{
		return;
	}

	const TArray<FWHRelicEntry> CurrentRelics = Relics;

	for (const FWHRelicEntry& Entry : CurrentRelics)
	{
		if (!IsEntryEquipped(Entry)
			|| (Entry.RemainingActivations != INDEX_NONE
				&& Entry.RemainingActivations <= 0))
		{
			continue;
		}

		const UWHItemRelicEffectFragment* RelicFragment =
			FindRelicFragment(Entry.DefinitionId);

		if (!Cast<UWHItemRelicDeathPreventionFragment>(
			RelicFragment))
		{
			continue;
		}

		// 발동 처리에서 원본 유물이 제거되어도 로그에 사용할 값은 유지합니다.
		const FGuid InstanceId = Entry.InstanceId;
		const FName DefinitionId = Entry.DefinitionId;

		if (!RecordSuccessfulActivation(InstanceId))
		{
			continue;
		}

		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHRelic] Death prevention activated Item=%s Instance=%s"),
			*DefinitionId.ToString(),
			*InstanceId.ToString());

		return;
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("[WHRelic] Death prevention message received, but no equipped revive relic was found."));
}

void UWHRelicComponent::OnRep_Relics()
{
	if (RuntimeEffects) RuntimeEffects->Synchronize(this);
	OnRelicsChanged.Broadcast();
}

void UWHRelicComponent::BroadcastRelicsChanged()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RefreshOwnedEffects();
	}

	OnRelicsChanged.Broadcast();

	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->ForceNetUpdate();
	}
}

const UWHItemRelicEffectFragment*
UWHRelicComponent::FindRelicFragment(
	FName DefinitionId) const
{
	const AActor* OwnerActor = GetOwner();

	const UGridInventoryComponent* Inventory =
		OwnerActor
			? OwnerActor->FindComponentByClass<
				UGridInventoryComponent>()
			: nullptr;

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return nullptr;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				DefinitionId,
				TEXT("FindRelicFragment"));

	if (!ItemRow || ItemRow->ItemDefinition.IsNull())
	{
		return nullptr;
	}

	const UWHItemDefinitionDataAsset* Definition =
		ItemRow->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		return nullptr;
	}

	for (const TObjectPtr<UWHItemFragment>& Fragment
		: Definition->Fragments)
	{
		if (const UWHItemRelicEffectFragment* RelicFragment =
			Cast<UWHItemRelicEffectFragment>(Fragment))
		{
			return RelicFragment;
		}
	}

	return nullptr;
}

void UWHRelicComponent::OnRep_BonusRelicSlotUnlocked()
{
	// 유물 목록과 해금 상태 중 어느 쪽이 먼저 복제되어도
	// 각각의 알림에서 UI를 다시 갱신합니다.
	OnRelicsChanged.Broadcast();
}

void UWHRelicComponent::SaveRunState(FWHRunSavePlayerStruct& OutState) const
{
	OutState.Relics = Relics;
	OutState.bBonusRelicSlotUnlocked = bBonusRelicSlotUnlocked;
}

void UWHRelicComponent::LoadRunState(const FWHRunSavePlayerStruct& InState)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	bBonusRelicSlotUnlocked = InState.bBonusRelicSlotUnlocked;
	Relics.Reset();
	for (const FWHRelicEntry& Saved : InState.Relics)
	{
		// 패치로 정의가 사라진 유물은 버린다. 잠긴 칸에 있던 유물은 보관함으로
		if (!Saved.InstanceId.IsValid() || !IsRelicDefinition(Saved.DefinitionId))
		{
			continue;
		}
		FWHRelicEntry& Entry = Relics.Add_GetRef(Saved);
		if (!IsRelicEquipSlotUnlocked(Entry.EquippedSlotIndex))
		{
			Entry.EquippedSlotIndex = INDEX_NONE;
		}
	}
	BroadcastRelicsChanged();
}
