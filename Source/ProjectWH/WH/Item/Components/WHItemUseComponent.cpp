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

	for (const FGameplayEffectSpecHandle& SpecHandle : EffectSpecs)
	{
		ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}

	Inventory->RemoveItem(ItemInstanceId, 1);
}