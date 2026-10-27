// WHItemUseComponent.cpp

#include "WHItemUseComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/DataTable.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemUseEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Item/Actors/WHItemPickup.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Components/WHRelicRuntimeComponent.h"
#include "WH/Item/Effects/WHRelicRuntimeEffects.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"

#include "GridInventoryPickup.h"


UWHItemUseComponent::UWHItemUseComponent()
{
	SetIsReplicatedByDefault(true);
}

void UWHItemUseComponent::RequestUseItem(FGuid ItemInstanceId)
{
	if (!ItemInstanceId.IsValid())
	{
		return;
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		UseItemOnServer(ItemInstanceId);
	}
	else
	{
		ServerUseItem(ItemInstanceId);
	}
}

void UWHItemUseComponent::ServerUseItem_Implementation(FGuid ItemInstanceId)
{
	UseItemOnServer(ItemInstanceId);
}

void UWHItemUseComponent::UseItemOnServer(FGuid ItemInstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ItemInstanceId.IsValid())
	{
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	if (!PlayerController || !PlayerController->PlayerState)
	{
		return;
	}

	UGridInventoryComponent* Inventory =
		PlayerController->PlayerState->FindComponentByClass<UGridInventoryComponent>();

	if (!Inventory || !Inventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot Slot;
	if (!Inventory->GetSlot(ItemInstanceId, Slot) || !Slot.Item)
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			Slot.Item->GetDefinitionId(),
			TEXT("UseItem"));

	if (!ItemRow || ItemRow->ItemDefinition.IsNull())
	{
		return;
	}

	const UWHItemDefinitionDataAsset* Definition =
		ItemRow->ItemDefinition.LoadSynchronous();

	if (!Definition)
	{
		return;
	}

	const UWHItemUseEffectFragment* UseFragment = nullptr;

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		UseFragment = Cast<UWHItemUseEffectFragment>(Fragment);

		if (UseFragment)
		{
			break;
		}
	}

	if (!UseFragment || UseFragment->Effects.IsEmpty())
	{
		return;
	}

	IAbilitySystemInterface* AbilitySystemInterface =
		Cast<IAbilitySystemInterface>(PlayerController->GetPawn());

	UAbilitySystemComponent* ASC =
		AbilitySystemInterface
		? AbilitySystemInterface->GetAbilitySystemComponent()
		: nullptr;

	if (!ASC)
	{
		return;
	}

		// 사용 금지 상태면 효과 적용·수량 차감 전에 거부.
	if (ASC->HasAnyMatchingGameplayTags(UseFragment->BlockedOwnerTags))
	{
		UE_LOG(LogTemp, Log,
			TEXT("[WHItemUse] Blocked Item=%s by owner tags."),
			*Slot.Item->GetDefinitionId().ToString());
		return;
	}

	TArray<FGameplayEffectSpecHandle> EffectSpecs;

	for (const FWHItemEffectSpecStruct& EffectData : UseFragment->Effects)
	{
		TSubclassOf<UGameplayEffect> EffectClass =
			EffectData.GameplayEffect.LoadSynchronous();

		if (!EffectClass)
		{
			return;
		}

		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddSourceObject(this);

		FGameplayEffectSpecHandle SpecHandle =
			ASC->MakeOutgoingSpec(
				EffectClass,
				EffectData.EffectLevel,
				Context);

		if (!SpecHandle.IsValid())
		{
			return;
		}

		TMap<FGameplayTag, float> Magnitudes =
			EffectData.SetByCallerMagnitudes;

		for (const TPair<FGameplayTag, float>& Override
			: ItemRow->UseEffectMagnitudeOverrides)
		{
			Magnitudes.Add(Override.Key, Override.Value);
		}

		for (const TPair<FGameplayTag, float>& Magnitude : Magnitudes)
		{
			SpecHandle.Data->SetSetByCallerMagnitude(
				Magnitude.Key,
				Magnitude.Value);
		}

		EffectSpecs.Add(SpecHandle);
	}

	const UWHCharacterAttributeSet* Attributes =
	ASC->GetSet<UWHCharacterAttributeSet>();

	if (!Attributes)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHItemUse] Character AttributeSet not found."));
		return;
	}

		// 수량 차감 후 Item이 제거될 수 있으므로 미리 기록.
	const FName DefinitionId = Slot.Item->GetDefinitionId();
	const int32 QuantityBefore = Slot.Item->GetQuantity();
	const float HealthBefore = Attributes->GetHealth();
	const float AttackPowerBefore = Attributes->GetAttackPower();
	const float DefenseBefore = Attributes->GetDefense();
	
	int32 AppliedCount = 0;

	for (const FGameplayEffectSpecHandle& SpecHandle : EffectSpecs)
	{
		const FActiveGameplayEffectHandle AppliedHandle =
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());

			// Instant GE는 IsValid()가 아니라 이 함수로 적용 여부를 확인.
		const bool bApplied = AppliedHandle.WasSuccessfullyApplied();
		AppliedCount += bApplied ? 1 : 0;
		if (bApplied && AppliedHandle.IsValid() && UseFragment->bZombieAura)
		{
			if (UWHRelicRuntimeComponent* Runtime = PlayerController->PlayerState->FindComponentByClass<UWHRelicRuntimeComponent>())
				Runtime->TrackZombieEffect(ASC, AppliedHandle);
		}
		if (bApplied && SpecHandle.Data->Def->IsA<UWHConsumableLifeStealEffect>())
		{
			if (UWHRelicRuntimeComponent* Runtime = PlayerController->PlayerState->FindComponentByClass<UWHRelicRuntimeComponent>())
				Runtime->RefreshConsumableLifeSteal();
		}

		UE_LOG(LogTemp, Log,
			TEXT("[WHItemUse] GE=%s Applied=%s"),
			*GetNameSafe(SpecHandle.Data->Def),
			bApplied ? TEXT("true") : TEXT("false"));
	}

	const float HealthAfter = Attributes->GetHealth();
	const float AttackPowerAfter = Attributes->GetAttackPower();
	const float DefenseAfter = Attributes->GetDefense();

	const EGridInventoryResult RemoveResult =
		Inventory->RemoveItem(ItemInstanceId, 1);

	if (RemoveResult == EGridInventoryResult::Success)
	{
		if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PlayerController->PlayerState))
		{
			WHPS->AddStat(EWHStatType::ConsumablesUsed);
		}
	}

	FGridInventorySlot RemainingSlot;
	const int32 QuantityAfter =
		Inventory->GetSlot(ItemInstanceId, RemainingSlot) && RemainingSlot.Item
		? RemainingSlot.Item->GetQuantity()
		: 0;

	UE_LOG(LogTemp, Log,
		TEXT("[WHItemUse] Item=%s Applied=%d/%d Health=%.1f->%.1f AttackPower=%.1f->%.1f Defense=%.1f->%.1f Quantity=%d->%d RemoveResult=%d"),
		*DefinitionId.ToString(),
		AppliedCount,
		EffectSpecs.Num(),
		HealthBefore,
		HealthAfter,
		AttackPowerBefore,
		AttackPowerAfter,
		DefenseBefore,
		DefenseAfter,
		QuantityBefore,
		QuantityAfter,
		static_cast<int32>(RemoveResult));
}

const FGameplayTagContainer* UWHItemUseComponent::FindBlockedOwnerTags(
	const UGridInventoryComponent* Inventory,
	FName DefinitionId)
{
	if (!Inventory || !Inventory->ItemDefinitions || DefinitionId.IsNone())
	{
		return nullptr;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			DefinitionId,
			TEXT("BlockedOwnerTags"),
			false);

	const UWHItemDefinitionDataAsset* Definition =
		ItemRow && !ItemRow->ItemDefinition.IsNull()
		? ItemRow->ItemDefinition.LoadSynchronous()
		: nullptr;

	if (!Definition)
	{
		return nullptr;
	}

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		if (const UWHItemUseEffectFragment* UseFragment =
			Cast<UWHItemUseEffectFragment>(Fragment))
		{
			return &UseFragment->BlockedOwnerTags;
		}
	}

	return nullptr;
}

void UWHItemUseComponent::RequestDropItem(FGuid ItemInstanceId)
{
	if (!ItemInstanceId.IsValid())
	{
		return;
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		DropItemOnServer(ItemInstanceId);
	}
	else
	{
		ServerDropItem(ItemInstanceId);
	}
}

void UWHItemUseComponent::ServerDropItem_Implementation(FGuid ItemInstanceId)
{
	DropItemOnServer(ItemInstanceId);
}

void UWHItemUseComponent::DropItemOnServer(FGuid ItemInstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ItemInstanceId.IsValid())
	{
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());

	UGridInventoryComponent* Inventory =
		PlayerController && PlayerController->PlayerState
		? PlayerController->PlayerState->FindComponentByClass<UGridInventoryComponent>()
		: nullptr;

	if (!Inventory)
	{
		return;
	}

	FGridInventorySlot Slot;

	if (!Inventory->GetSlot(ItemInstanceId, Slot) || !Slot.Item)
	{
		return;
	}

	const bool bEquipped =
		Slot.EquippedSlot != EGridEquipmentSlot::None;

	// 장착 때문에 그리드에서 분리된 아이템은 허용한다.
	// 다른 이유로 분리된 아이템은 계속 막는다.
	if (Slot.bDetached && !bEquipped)
	{
		return;
	}

	// 게임에서 정한 장비 해제 제한도 지킨다.
	if (bEquipped
		&& !Inventory->CanUnequipItemByPolicy(
			ItemInstanceId, Slot.EquippedSlot))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHItemDrop] Equipment removal rejected by policy."));
		return;
	}

	const FName DefinitionId = Slot.Item->GetDefinitionId();
	const int32 DropCount = Slot.Item->GetQuantity();

	if (DropBehavior == EWHItemDropBehavior::DestroyItem)
	{
		const EGridInventoryResult Result =
			Inventory->RemoveItem(ItemInstanceId, DropCount);

		UE_LOG(LogTemp, Log,
			TEXT("[WHItemDrop] Destroy Item=%s Count=%d Result=%d"),
			*DefinitionId.ToString(),
			DropCount,
			static_cast<int32>(Result));

		return;
	}

	APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;

	if (!Pawn || !PickupClass || !GetWorld())
	{
		return;
	}

		if (!PickupClass->IsChildOf(AWHItemPickup::StaticClass()))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHItemDrop] PickupClass must derive from WHItemPickup."));

		return;
	}

	FWHItemInstanceStatsStruct EquipmentData;

	const bool bIsEquipment =
		Slot.EquipmentType != EGridEquipmentSlot::None;

	if (bIsEquipment)
	{
		const UWHItemInstanceStatsComponent* InstanceStats =
			PlayerController->PlayerState
				->FindComponentByClass<UWHItemInstanceStatsComponent>();

		if (!InstanceStats
			|| !InstanceStats->TryGetItemStats(
				ItemInstanceId,
				EquipmentData))
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("[WHItemDrop] Equipment stats missing. Instance=%s"),
				*ItemInstanceId.ToString());

			return;
		}
	}

	const FVector SpawnLocation =
		Pawn->GetActorLocation()
		+ Pawn->GetActorForwardVector() * DropDistance
		+ FVector(0.0f, 0.0f, DropHeight);

	const FTransform SpawnTransform(
		Pawn->GetActorRotation(),
		SpawnLocation);

	AWHItemPickup* Pickup =
		GetWorld()->SpawnActorDeferred<AWHItemPickup>(
			PickupClass.Get(),
			SpawnTransform,
			Pawn,
			Pawn,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(Pickup))
	{
		return;
	}

	if (!Pickup->InitializeDroppedItem(
		DefinitionId,
		DropCount,
		bIsEquipment ? &EquipmentData : nullptr))
	{
		Pickup->Destroy();
		return;
	}

	// 이 시점에도 수집은 차단되어 있습니다.
	Pickup->FinishSpawning(SpawnTransform);

	if (!IsValid(Pickup) || Pickup->IsActorBeingDestroyed())
	{
		return;
	}

	// BP 생성 과정에서 아이템 데이터가 변경되었다면 중단합니다.
	if (Pickup->DefinitionId != DefinitionId
		|| Pickup->Count != DropCount)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHItemDrop] Pickup data changed during construction."));

		Pickup->Destroy();
		return;
	}

	const EGridInventoryResult RemoveResult =
		Inventory->RemoveItem(ItemInstanceId, DropCount);

	if (RemoveResult != EGridInventoryResult::Success)
	{
		Pickup->Destroy();
		return;
	}

	// 원본 제거에 성공하면 Adapter의 기존 기록도 정리됩니다.
	// EquipmentData는 이미 복사한 값이므로 여기서도 사용할 수 있습니다.
	for (const FWHItemStatRollStruct& Roll : EquipmentData.Rolls)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHItemDropStats] Item=%s Tag=%s Bonus=%d"),
			*DefinitionId.ToString(),
			*Roll.StatTag.ToString(),
			Roll.Bonus);
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHItemDrop] Spawned Item=%s Count=%d"),
		*DefinitionId.ToString(),
		DropCount);

	// 원본 제거를 완료한 뒤 수집을 허용합니다.
	// 즉시 재획득되어 Pickup이 파괴될 수 있으므로 이후에는 접근하지 않습니다.
	Pickup->ActivatePickup();
}


void UWHItemUseComponent::RequestDropRelic(
	FGuid RelicInstanceId)
{
	if (!GetOwner() || !RelicInstanceId.IsValid())
	{
		return;
	}

	if (GetOwner()->HasAuthority())
	{
		DropRelicOnServer(RelicInstanceId);
	}
	else
	{
		ServerDropRelic(RelicInstanceId);
	}
}

void UWHItemUseComponent::ServerDropRelic_Implementation(
	FGuid RelicInstanceId)
{
	DropRelicOnServer(RelicInstanceId);
}

void UWHItemUseComponent::DropRelicOnServer(
	FGuid RelicInstanceId)
{
	if (!GetOwner()
		|| !GetOwner()->HasAuthority()
		|| !RelicInstanceId.IsValid())
	{
		return;
	}

	APlayerController* PlayerController =
		Cast<APlayerController>(GetOwner());

	APlayerState* PlayerState = PlayerController
		? PlayerController->PlayerState.Get()
		: nullptr;

	UWHRelicComponent* Relics = IsValid(PlayerState)
		? PlayerState->FindComponentByClass<UWHRelicComponent>()
		: nullptr;

	if (!IsValid(Relics))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicDrop] WHRelicComponent missing."));
		return;
	}

	FWHRelicEntry DroppedEntry;

	if (!Relics->FindRelic(RelicInstanceId, DroppedEntry))
	{
		return;
	}

	// 즉시 삭제: 월드 액터를 만들지 않습니다.
	if (RelicDropBehavior == EWHItemDropBehavior::DestroyItem)
	{
		const bool bRemoved = Relics->RemoveRelic(RelicInstanceId);

		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHRelicDrop] Destroy Item=%s Instance=%s Success=%d"),
			*DroppedEntry.DefinitionId.ToString(),
			*RelicInstanceId.ToString(),
			bRemoved ? 1 : 0);

		return;
	}

	if (RelicDropBehavior != EWHItemDropBehavior::SpawnWorldPickup)
	{
		return;
	}

	APawn* Pawn = PlayerController->GetPawn();
	UWorld* World = GetWorld();

	if (!IsValid(Pawn) || !World || !PickupClass)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicDrop] Pawn, World or PickupClass missing."));
		return;
	}

	if (!PickupClass->IsChildOf(AWHItemPickup::StaticClass()))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("[WHRelicDrop] PickupClass must derive from WHItemPickup."));
		return;
	}

	const FVector SpawnLocation =
		Pawn->GetActorLocation()
		+ Pawn->GetActorForwardVector() * DropDistance
		+ FVector(0.0f, 0.0f, DropHeight);

	const FTransform SpawnTransform(
		Pawn->GetActorRotation(),
		SpawnLocation);

	// 상태를 먼저 넣기 위해 지연 스폰합니다.
	AWHItemPickup* Pickup =
		World->SpawnActorDeferred<AWHItemPickup>(
			PickupClass.Get(),
			SpawnTransform,
			Pawn,
			Pawn,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(Pickup))
	{
		return;
	}

	if (!Pickup->InitializeDroppedRelic(DroppedEntry))
	{
		Pickup->Destroy();
		return;
	}

	Pickup->FinishSpawning(SpawnTransform);

	if (!IsValid(Pickup) || Pickup->IsActorBeingDestroyed())
	{
		return;
	}

	// BP의 Construction Script 등이 데이터를 바꿨다면 취소합니다.
	if (Pickup->DefinitionId != DroppedEntry.DefinitionId
		|| Pickup->Count != 1)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicDrop] Pickup data changed during spawning."));

		Pickup->Destroy();
		return;
	}

	// 스폰 과정에서 원본 유물이 바뀌거나 사라졌다면 취소합니다.
	FWHRelicEntry CurrentEntry;

	if (!IsValid(Relics)
		|| !Relics->FindRelic(RelicInstanceId, CurrentEntry)
		|| CurrentEntry.DefinitionId != DroppedEntry.DefinitionId
		|| CurrentEntry.RemainingActivations
			!= DroppedEntry.RemainingActivations
		|| CurrentEntry.EquippedSlotIndex
			!= DroppedEntry.EquippedSlotIndex)
	{
		Pickup->Destroy();
		return;
	}

	// 픽업 준비 성공 후에만 원본을 제거합니다.
	// 기존 RemoveRelic이 착용 효과 정리와 UI 갱신도 처리합니다.
	if (!Relics->RemoveRelic(RelicInstanceId))
	{
		Pickup->Destroy();
		return;
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRelicDrop] Spawned Item=%s Instance=%s Remaining=%d"),
		*DroppedEntry.DefinitionId.ToString(),
		*RelicInstanceId.ToString(),
		DroppedEntry.RemainingActivations);

	// 원본 제거가 끝났으므로 이제 다른 플레이어도 주울 수 있습니다.
	Pickup->ActivatePickup();
}
