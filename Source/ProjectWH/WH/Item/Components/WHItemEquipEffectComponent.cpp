//WHItemEquipEffectComponent.cpp

#include "WHItemEquipEffectComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/DataTable.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemEquipEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

UWHItemEquipEffectComponent::UWHItemEquipEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHItemEquipEffectComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	APlayerController* PlayerController =
		Cast<APlayerController>(GetOwner());

	if (!PlayerController || !PlayerController->PlayerState)
	{
		return;
	}

	Inventory = PlayerController->PlayerState
		->FindComponentByClass<UGridInventoryComponent>();

	if (!Inventory)
	{
		return;
	}

	Inventory->OnInventoryChanged.AddUniqueDynamic(
		this,
		&ThisClass::RefreshEquippedEffects);

	RefreshEquippedEffects();
}

void UWHItemEquipEffectComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (Inventory)
	{
		Inventory->OnInventoryChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshEquippedEffects);
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RemoveAllEquipmentEffects();
	}

	Inventory = nullptr;

	Super::EndPlay(EndPlayReason);
}

UAbilitySystemComponent*
UWHItemEquipEffectComponent::GetOwnerAbilitySystem() const
{
	const APlayerController* PlayerController =
		Cast<APlayerController>(GetOwner());

	IAbilitySystemInterface* AbilitySystemInterface =
		PlayerController
		? Cast<IAbilitySystemInterface>(PlayerController->GetPawn())
		: nullptr;

	return AbilitySystemInterface
		? AbilitySystemInterface->GetAbilitySystemComponent()
		: nullptr;
}

void UWHItemEquipEffectComponent::RefreshEquippedEffects()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Inventory)
	{
		return;
	}

	UAbilitySystemComponent* ASC = GetOwnerAbilitySystem();

	if (!ASC || !Inventory->ItemDefinitions)
	{
		return;
	}

	TSet<FGuid> EquippedInstanceIds;

	for (const FGridInventorySlot& Slot : Inventory->GetSlotsView())
	{
		if (!Slot.InstanceId.IsValid()
			|| !Slot.Item
			|| Slot.EquippedSlot == EGridEquipmentSlot::None)
		{
			continue;
		}

		EquippedInstanceIds.Add(Slot.InstanceId);

		if (!ActiveEffectsByInstance.Contains(Slot.InstanceId))
		{
			ApplyEffectsForEquippedSlot(Slot, ASC);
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

	for (const FGuid& InstanceId : RemovedInstanceIds)
	{
		RemoveEffectsForInstance(InstanceId);
	}
}

void UWHItemEquipEffectComponent::ApplyEffectsForEquippedSlot(
	const FGridInventorySlot& Slot,
	UAbilitySystemComponent* ASC)
{
	const FWHItemDefinitionRowStruct* ItemRow =
		Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			Slot.Item->GetDefinitionId(),
			TEXT("ApplyEquipmentEffects"));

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

	TArray<FActiveGameplayEffectHandle> AppliedHandles;

	for (const TObjectPtr<UWHItemFragment>& Fragment : Definition->Fragments)
	{
		const UWHItemEquipEffectFragment* EquipFragment =
			Cast<UWHItemEquipEffectFragment>(Fragment);

		if (!EquipFragment)
		{
			continue;
		}

		for (const FWHItemEffectSpecStruct& EffectData
			: EquipFragment->Effects)
		{
			TSubclassOf<UGameplayEffect> EffectClass =
				EffectData.GameplayEffect.LoadSynchronous();

			if (!EffectClass)
			{
				continue;
			}

			FGameplayEffectContextHandle Context =
				ASC->MakeEffectContext();

			Context.AddSourceObject(Slot.Item.Get());

			FGameplayEffectSpecHandle SpecHandle =
				ASC->MakeOutgoingSpec(
					EffectClass,
					EffectData.EffectLevel,
					Context);

			if (!SpecHandle.IsValid())
			{
				continue;
			}

			for (const TPair<FGameplayTag, float>& Magnitude
				: EffectData.SetByCallerMagnitudes)
			{
				SpecHandle.Data->SetSetByCallerMagnitude(
					Magnitude.Key,
					Magnitude.Value);
			}

			const FActiveGameplayEffectHandle Handle =
				ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());

			if (Handle.WasSuccessfullyApplied())
			{
				AppliedHandles.Add(Handle);
			}
		}
	}

	if (!AppliedHandles.IsEmpty())
	{
		ActiveEffectsByInstance.Add(
			Slot.InstanceId,
			MoveTemp(AppliedHandles));

		const UWHCharacterAttributeSet* Attributes =
			ASC->GetSet<UWHCharacterAttributeSet>();

		UE_LOG(LogTemp, Log,
			TEXT("[WHItemEquip] Applied Item=%s Instance=%s AttackPower=%.1f"),
			*Slot.Item->GetDefinitionId().ToString(),
			*Slot.InstanceId.ToString(),
			Attributes ? Attributes->GetAttackPower() : -1.0f);
	}
}

void UWHItemEquipEffectComponent::RemoveEffectsForInstance(
	const FGuid& InstanceId)
{
	UAbilitySystemComponent* ASC = GetOwnerAbilitySystem();

	if (const TArray<FActiveGameplayEffectHandle>* Handles =
		ActiveEffectsByInstance.Find(InstanceId))
	{
		if (ASC)
		{
			for (const FActiveGameplayEffectHandle& Handle : *Handles)
			{
				ASC->RemoveActiveGameplayEffect(Handle);
			}
		}

		ActiveEffectsByInstance.Remove(InstanceId);

		const UWHCharacterAttributeSet* Attributes =
	ASC ? ASC->GetSet<UWHCharacterAttributeSet>() : nullptr;

		UE_LOG(LogTemp, Log,
			TEXT("[WHItemEquip] Removed Instance=%s AttackPower=%.1f"),
			*InstanceId.ToString(),
			Attributes ? Attributes->GetAttackPower() : -1.0f);
	}
}

void UWHItemEquipEffectComponent::RemoveAllEquipmentEffects()
{
	TArray<FGuid> InstanceIds;
	ActiveEffectsByInstance.GetKeys(InstanceIds);

	for (const FGuid& InstanceId : InstanceIds)
	{
		RemoveEffectsForInstance(InstanceId);
	}
}