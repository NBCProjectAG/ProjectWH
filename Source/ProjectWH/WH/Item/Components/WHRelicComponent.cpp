// WHRelicComponent.cpp

#include "WHRelicComponent.h"

#include "Net/UnrealNetwork.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameplayMessageSubsystem.h"

#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Item/Fragments/WHItemRelicDeathPreventionFragment.h"

#include "GridInventoryComponent.h"

#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemRelicEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

UWHRelicComponent::UWHRelicComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHRelicComponent::BeginPlay()
{
	Super::BeginPlay();

	APlayerState* PlayerState =	Cast<APlayerState>(GetOwner());

	if (!PlayerState || !PlayerState->HasAuthority())
	{
		return;
	}

	PlayerState->OnPawnSet.AddUniqueDynamic(
		this,
		&ThisClass::HandlePawnSet);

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

	const int32 FreeSlotCount =
		FMath::Max(0, MaxRelicSlots - Relics.Num());

	const int32 AddCount =
		FMath::Min(Count, FreeSlotCount);

	for (int32 Index = 0; Index < AddCount; ++Index)
	{
		FWHRelicEntry& NewEntry =
			Relics.AddDefaulted_GetRef();

		NewEntry.InstanceId = FGuid::NewGuid();
		NewEntry.DefinitionId = DefinitionId;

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

	TSet<FGuid> CurrentRelicInstanceIds;

	for (const FWHRelicEntry& Entry : Relics)
	{
		if (!Entry.InstanceId.IsValid())
		{
			continue;
		}

		CurrentRelicInstanceIds.Add(Entry.InstanceId);

		if (!ActiveEffectsByInstance.Contains(
			Entry.InstanceId))
		{
			ApplyOwnedEffectsForRelic(
				Entry,
				AbilitySystem);
		}
	}

	TArray<FGuid> RemovedInstanceIds;

	for (const TPair<
		FGuid,
		TArray<FActiveGameplayEffectHandle>>& Pair
		: ActiveEffectsByInstance)
	{
		if (!CurrentRelicInstanceIds.Contains(Pair.Key))
		{
			RemovedInstanceIds.Add(Pair.Key);
		}
	}

	for (const FGuid& InstanceId : RemovedInstanceIds)
	{
		RemoveEffectsForInstance(
			InstanceId,
			AbilitySystem);
	}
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
		|| !GetOwner())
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

	for (const FWHRelicEntry& Entry : Relics)
	{
		const UWHItemRelicEffectFragment* RelicFragment =
			FindRelicFragment(Entry.DefinitionId);

		if (!Cast<UWHItemRelicDeathPreventionFragment>(
			RelicFragment))
		{
			continue;
		}

		const FGuid InstanceId = Entry.InstanceId;

		if (RecordSuccessfulActivation(InstanceId))
		{
			UE_LOG(
				LogTemp,
				Log,
				TEXT("[WHRelic] Death prevention activated Item=%s Instance=%s"),
				*Entry.DefinitionId.ToString(),
				*InstanceId.ToString());
		}

		return;
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("[WHRelic] Death prevention message received, but no revive relic was found."));
}

void UWHRelicComponent::OnRep_Relics()
{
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