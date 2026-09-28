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

	int32 AppliedCount = 0;

	for (const FGameplayEffectSpecHandle& SpecHandle : EffectSpecs)
	{
		const FActiveGameplayEffectHandle AppliedHandle =
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());

			// Instant GE는 IsValid()가 아니라 이 함수로 적용 여부를 확인.
		const bool bApplied = AppliedHandle.WasSuccessfullyApplied();
		AppliedCount += bApplied ? 1 : 0;

		UE_LOG(LogTemp, Log,
			TEXT("[WHItemUse] GE=%s Applied=%s"),
			*GetNameSafe(SpecHandle.Data->Def),
			bApplied ? TEXT("true") : TEXT("false"));
	}

	const float HealthAfter = Attributes->GetHealth();

	const EGridInventoryResult RemoveResult =
		Inventory->RemoveItem(ItemInstanceId, 1);

	FGridInventorySlot RemainingSlot;
	const int32 QuantityAfter =
		Inventory->GetSlot(ItemInstanceId, RemainingSlot) && RemainingSlot.Item
		? RemainingSlot.Item->GetQuantity()
		: 0;

	UE_LOG(LogTemp, Log,
		TEXT("[WHItemUse] Item=%s Applied=%d/%d Health=%.1f->%.1f MaxHealth=%.1f Quantity=%d->%d RemoveResult=%d"),
		*DefinitionId.ToString(),
		AppliedCount,
		EffectSpecs.Num(),
		HealthBefore,
		HealthAfter,
		Attributes->GetMaxHealth(),
		QuantityBefore,
		QuantityAfter,
		static_cast<int32>(RemoveResult));
}