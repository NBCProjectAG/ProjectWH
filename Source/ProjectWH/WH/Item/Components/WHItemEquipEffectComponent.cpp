//WHItemEquipEffectComponent.cpp

#include "WHItemEquipEffectComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/DataTable.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Fragments/WHItemEquipEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"

UWHItemEquipEffectComponent::UWHItemEquipEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
}

float UWHItemEquipEffectComponent::GetEquipmentEffectMagnitude(FGameplayTag StatTag, float DisplayValue)
{
	// DT/rolls store percentage points (8 means +8%). The GE expects a neutral multiplier of 1.
	return StatTag.GetTagName() == FName(TEXT("Data.Equipment.MoveSpeed"))
		? 1.f + DisplayValue * 0.01f : DisplayValue;
}

void UWHItemEquipEffectComponent::BindMoveSpeed(UAbilitySystemComponent* ASC)
{
	if (ASC && !ASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute())) ASC = nullptr;
	if (MoveSpeedASC.Get() == ASC) return;
	if (MoveSpeedASC.IsValid())
		MoveSpeedASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedChangedHandle);
	MoveSpeedChangedHandle.Reset();
	MoveSpeedASC = ASC;
	if (!ASC) return;
	MoveSpeedChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute())
		.AddUObject(this, &ThisClass::OnMoveSpeedChanged);
	UpdateMoveSpeed();
}

void UWHItemEquipEffectComponent::UpdateMoveSpeed()
{
	if (!MoveSpeedASC.IsValid()) return;
	if (ACharacter* Character = Cast<ACharacter>(MoveSpeedASC->GetAvatarActor()))
		Character->GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.f, MoveSpeedASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute()));
}

void UWHItemEquipEffectComponent::OnMoveSpeedChanged(const FOnAttributeChangeData& Data) { UpdateMoveSpeed(); }

void UWHItemEquipEffectComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Pawn/ASC creation and replacement can occur after controller BeginPlay on both server and owner client.
	BindMoveSpeed(GetOwnerAbilitySystem());
}

void UWHItemEquipEffectComponent::BeginPlay()
{
	Super::BeginPlay();
	BindMoveSpeed(GetOwnerAbilitySystem());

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
	
	InstanceStats = PlayerController->PlayerState
	->FindComponentByClass<UWHItemInstanceStatsComponent>();

	if (InstanceStats)
	{
		// 인벤토리 추가 알림보다 옵션 등록이 늦으면,
		// 등록 완료 후 장착 효과를 다시 확인합니다.
		InstanceStats->OnItemStatsChanged.AddUniqueDynamic(
			this,
			&ThisClass::RefreshEquippedEffects);
	}
	else
	{
		UE_LOG(LogTemp, Error,
			TEXT("[WHItemEquip] WHItemInstanceStatsComponent missing."));
	}

	Inventory->OnInventoryChanged.AddUniqueDynamic(
		this,
		&ThisClass::RefreshEquippedEffects);

	RefreshEquippedEffects();
}

void UWHItemEquipEffectComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(InstanceStats))
	{
		InstanceStats->OnItemStatsChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshEquippedEffects);
	}

	InstanceStats = nullptr;
	BindMoveSpeed(nullptr);
	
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
	
	// 이전 장비 효과를 먼저 제거한 뒤 새 장비 효과를 적용합니다.
	for (const FGridInventorySlot& InventorySlot : Inventory->GetSlotsView())
	{
		if (!InventorySlot.InstanceId.IsValid()
			|| !IsValid(InventorySlot.Item.Get())
			|| InventorySlot.EquippedSlot == EGridEquipmentSlot::None)
		{
			continue;
		}

		if (!ActiveEffectsByInstance.Contains(InventorySlot.InstanceId))
		{
			ApplyEffectsForEquippedSlot(InventorySlot, ASC);
		}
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

	// DT에 정의된 수치는 기본값 + 이 장비에 저장된 추가값으로 계산합니다.
	TMap<FGameplayTag, float> EquipmentMagnitudes;

	if (!ItemRow->EquipmentStats.IsEmpty())
	{
		FWHItemInstanceStatsStruct ItemStats;

		if (!IsValid(InstanceStats)
			|| !InstanceStats->TryGetItemStats(Slot.InstanceId, ItemStats))
		{
			// 옵션이 없는 상태로 기본 효과부터 적용하지 않습니다.
			// 등록 완료 알림이 오면 RefreshEquippedEffects에서 다시 시도합니다.
			UE_LOG(LogTemp, Warning,
				TEXT("[WHItemEquip] Stats not ready. Item=%s Instance=%s"),
				*Slot.Item->GetDefinitionId().ToString(),
				*Slot.InstanceId.ToString());

			return;
		}

		for (const FWHItemStatDefinitionStruct& Stat
			: ItemRow->EquipmentStats)
		{
			if (!Stat.StatTag.IsValid()
				|| EquipmentMagnitudes.Contains(Stat.StatTag)
				|| !FMath::IsFinite(Stat.BaseValue))
			{
				UE_LOG(LogTemp, Error,
					TEXT("[WHItemEquip] Invalid DT stat. Item=%s Tag=%s"),
					*Slot.Item->GetDefinitionId().ToString(),
					*Stat.StatTag.ToString());

				return;
			}

			const FWHItemStatRollStruct* SavedRoll =
				ItemStats.Rolls.FindByPredicate(
					[&Stat](const FWHItemStatRollStruct& Roll)
					{
						return Roll.StatTag == Stat.StatTag;
					});

			if (!SavedRoll)
			{
				UE_LOG(LogTemp, Error,
					TEXT("[WHItemEquip] Stat roll missing. Item=%s Tag=%s"),
					*Slot.Item->GetDefinitionId().ToString(),
					*Stat.StatTag.ToString());

				return;
			}

			const float FinalMagnitude =
				Stat.BaseValue + static_cast<float>(SavedRoll->Bonus);

			if (!FMath::IsFinite(FinalMagnitude))
			{
				UE_LOG(LogTemp, Error,
					TEXT("[WHItemEquip] Invalid final magnitude. Item=%s Tag=%s"),
					*Slot.Item->GetDefinitionId().ToString(),
					*Stat.StatTag.ToString());

				return;
			}

			EquipmentMagnitudes.Add(Stat.StatTag, GetEquipmentEffectMagnitude(Stat.StatTag, FinalMagnitude));

			UE_LOG(LogTemp, Log,
				TEXT("[WHItemEquipStats] Item=%s Tag=%s Base=%.1f Bonus=%d Final=%.1f"),
				*Slot.Item->GetDefinitionId().ToString(),
				*Stat.StatTag.ToString(),
				Stat.BaseValue,
				SavedRoll->Bonus,
				FinalMagnitude);
		}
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

			// DA 값은 기본 설정으로 사용합니다.
			// 같은 태그가 DT에도 있으면 DT 기본값 + 인스턴스 추가값으로 덮어씁니다.
			for (const TPair<FGameplayTag, float>& Magnitude
				: EquipmentMagnitudes)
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
