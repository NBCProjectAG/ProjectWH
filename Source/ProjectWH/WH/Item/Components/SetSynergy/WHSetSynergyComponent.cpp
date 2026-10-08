//WHSetSynergyComponent.cpp

#include "WHSetSynergyComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

UWHSetSynergyComponent::UWHSetSynergyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHSetSynergyComponent::BeginPlay()
{
	Super::BeginPlay();

	APlayerState* OwnerPlayerState = Cast<APlayerState>(GetOwner());

	if (!OwnerPlayerState || !OwnerPlayerState->HasAuthority())
	{
		return;
	}

	OwnerPlayerState->OnPawnSet.AddUniqueDynamic(this, &ThisClass::HandlePawnSet);

	RefreshSetSynergies();
}

void UWHSetSynergyComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;

	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(RetryTimer);
	}

	if (APlayerState* OwnerPlayerState = Cast<APlayerState>(GetOwner()))
	{
		OwnerPlayerState->OnPawnSet.RemoveDynamic(this, &ThisClass::HandlePawnSet);
	}

	if (IsValid(Inventory))
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::RefreshSetSynergies);
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RemoveAllSynergyEffects();
	}

	AppliedAbilitySystem.Reset();
	Inventory = nullptr;

	Super::EndPlay(EndPlayReason);
}

void UWHSetSynergyComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(UWHSetSynergyComponent,SetSynergyStates,COND_OwnerOnly);

	DOREPLIFETIME_CONDITION(UWHSetSynergyComponent, bEnableSetSynergy, COND_OwnerOnly);

	DOREPLIFETIME_CONDITION(UWHSetSynergyComponent, bShowSetSynergyPoints, COND_OwnerOnly);
}

void UWHSetSynergyComponent::OnRep_SetSynergyState()
{
	OnSetSynergiesChanged.Broadcast();
}

void UWHSetSynergyComponent::HandlePawnSet(APlayerState* InPlayerState, APawn* InNewPawn, APawn* InOldPawn)
{
		// 기존 Pawn의 ASC에 적용했던 효과부터 제거.
	RemoveAllSynergyEffects();
	AppliedAbilitySystem.Reset();

	RefreshSetSynergies();
}

void UWHSetSynergyComponent::BindInventory()
{
	UGridInventoryComponent* FoundInventory = GetOwner()
		? GetOwner()->FindComponentByClass<UGridInventoryComponent>()
		: nullptr;

	if (Inventory == FoundInventory)
	{
		return;
	}

	if (IsValid(Inventory))
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::RefreshSetSynergies);
	}

	Inventory = FoundInventory;

	if (IsValid(Inventory))
	{
		Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::RefreshSetSynergies);
	}
}

void UWHSetSynergyComponent::ScheduleRefresh()
{
	if (bEndingPlay || !GetWorld())
	{
		return;
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();

	if (!TimerManager.IsTimerActive(RetryTimer))
	{
		TimerManager.SetTimer(RetryTimer, this, &ThisClass::RefreshSetSynergies, 0.25f, false);
	}
}

void UWHSetSynergyComponent::SetSynergyEnabled(bool bInEnabled)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()
		|| bEnableSetSynergy == bInEnabled)
	{
		return;
	}

	bEnableSetSynergy = bInEnabled;
	RefreshSetSynergies();
}

void UWHSetSynergyComponent::SetSynergyPointsVisible(bool bInVisible)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bShowSetSynergyPoints == bInVisible)
	{
		return;
	}

	bShowSetSynergyPoints = bInVisible;

	GetOwner()->ForceNetUpdate();
	OnRep_SetSynergyState();
}

	// 현재 상태에 맞춰 세트 효과 적용.
void UWHSetSynergyComponent::RefreshSetSynergies()
{
	if (bEndingPlay || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

		// GE 적용 중 다른 알림이 들어오면 다음 호출에서 재계산.
	if (bRefreshing)
	{
		ScheduleRefresh();
		return;
	}

	TGuardValue<bool> RefreshGuard(bRefreshing, true);

	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(RetryTimer);
	}

	BindInventory();

	SetSynergyStates.Reset();

	if (!bEnableSetSynergy)
	{
		RemoveAllSynergyEffects();

		GetOwner()->ForceNetUpdate();
		OnRep_SetSynergyState();
		return;
	}

	if (!IsValid(Inventory))
	{
		RemoveAllSynergyEffects();
		ScheduleRefresh();

		GetOwner()->ForceNetUpdate();
		OnRep_SetSynergyState();
		return;
	}

		// 다른 Row Struct의 DT가 잘못 연결된 경우를 방지.
	const bool bValidItemTable = IsValid(Inventory->ItemDefinitions)
		&& Inventory->ItemDefinitions->GetRowStruct()
		&& Inventory->ItemDefinitions->GetRowStruct()->IsChildOf(
			FWHItemDefinitionRowStruct::StaticStruct());

	const bool bValidSynergyTable =	IsValid(SetSynergyTable)
		&& SetSynergyTable->GetRowStruct()
		&& SetSynergyTable->GetRowStruct()->IsChildOf(
			FWHSetSynergyRowStruct::StaticStruct());

	if (!bValidItemTable || !bValidSynergyTable)
	{
		RemoveAllSynergyEffects();

		UE_LOG(LogTemp, Error, TEXT("[WHSetSynergy] Invalid item or synergy table."));

		GetOwner()->ForceNetUpdate();
		OnRep_SetSynergyState();
		return;
	}

	APlayerState* OwnerPlayerState = Cast<APlayerState>(GetOwner());

	APawn* OwnerPawn = OwnerPlayerState ? OwnerPlayerState->GetPawn() : nullptr;

	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(OwnerPawn);

	UAbilitySystemComponent* ASC = AbilityInterface ? AbilityInterface->GetAbilitySystemComponent() : nullptr;

	if (AppliedAbilitySystem.Get() != ASC)
	{
		RemoveAllSynergyEffects();
		AppliedAbilitySystem = ASC;
	}

	// Pawn 생성 직후에는 ASC 초기화가 아직 끝나지 않을 수 있습니다.
	if (!IsValid(ASC)|| ASC->GetAvatarActor() != OwnerPawn || !ASC->GetSet<UWHCharacterAttributeSet>())
	{
		RemoveAllSynergyEffects();
		ScheduleRefresh();

		GetOwner()->ForceNetUpdate();
		OnRep_SetSynergyState();
		return;
	}

	TMap<FName, int32> TotalPoints;

	// GE 적용 도중 인벤토리가 변경되어도 순회가 깨지지 않게 복사합니다.
	const TArray<FGridInventorySlot> Slots = Inventory->GetSlots();

	for (const FGridInventorySlot& Slot : Slots)
	{
		if (!Slot.InstanceId.IsValid() || !IsValid(Slot.Item.Get())
			|| Slot.EquippedSlot == EGridEquipmentSlot::None
			|| !Inventory->IsEquipmentSlotEnabled(Slot.EquippedSlot))
		{
			continue;
		}

			// 현재 플러그인에서는 착용 아이템도 bDetached=true.
			// EquippedSlot 으로 착용 관리.(GridInven Comp 내의 EquippedSlot != None만 점수 계산.)
			// 따라서 bDetached로 착용 아이템을 제외하지 않음.
		const FWHItemDefinitionRowStruct* ItemRow =
			Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(Slot.Item->GetDefinitionId(),TEXT("WHSetSynergyItem"), false);

		if (!ItemRow)
		{
			continue;
		}

		for (const TPair<FName, int32>& Point : ItemRow->SetSynergyPoints)
		{
			if (Point.Key.IsNone() || Point.Value <= 0)
			{
				continue;
			}

			int32& Total = TotalPoints.FindOrAdd(Point.Key);

			const int64 NewTotal = static_cast<int64>(Total) + Point.Value;

			Total = static_cast<int32>(FMath::Min<int64>(NewTotal, MAX_int32));
		}
	}

	TArray<FName> RuleNames = SetSynergyTable->GetRowNames();

	RuleNames.Sort([](const FName& Left, const FName& Right)
		{
			return Left.LexicalLess(Right);
		});

		// DT에서 삭제된 규칙의 효과도 정리.
	TArray<FName> ExistingEffectIds;
	ActiveEffects.GetKeys(ExistingEffectIds);

	for (const FName EffectId : ExistingEffectIds)
	{
		if (!RuleNames.Contains(EffectId))
		{
			RemoveSynergyEffect(EffectId);
		}
	}

	for (const FName RuleId : RuleNames)
	{
		const FWHSetSynergyRowStruct* Rule =
			SetSynergyTable->FindRow<FWHSetSynergyRowStruct>(
				RuleId,
				TEXT("WHSetSynergyRule"),
				false);

		if (!Rule)
		{
			continue;
		}

		FWHSetSynergyStateStruct State;
		State.SynergyId = RuleId;
		State.DisplayName = Rule->DisplayName;
		State.Description = Rule->Description;
		State.Points = TotalPoints.FindRef(RuleId);
		State.RequiredPoints = FMath::Max(1, Rule->RequiredPoints);

		if (State.Points >= State.RequiredPoints)
		{
			State.bActive = ApplySynergyEffect(RuleId, *Rule, ASC);
		}
		else
		{
			RemoveSynergyEffect(RuleId);
		}

		SetSynergyStates.Add(MoveTemp(State));
	}

	GetOwner()->ForceNetUpdate();
	OnRep_SetSynergyState();
}

bool UWHSetSynergyComponent::ApplySynergyEffect(
	FName SynergyId,
	const FWHSetSynergyRowStruct& Rule,
	UAbilitySystemComponent* ASC)
{
	if (!IsValid(ASC))
	{
		return false;
	}

	
		// 이미 적용되어 있으면 다시 적용하지 않음.
		// 인벤토리 변경마다 공격력이 중복 증가하는 것을 방지.
	if (const FActiveGameplayEffectHandle* ExistingHandle =	ActiveEffects.Find(SynergyId))
	{
		if (ASC->GetActiveGameplayEffect(*ExistingHandle))
		{
			return true;
		}

		ActiveEffects.Remove(SynergyId);
	}

	TSubclassOf<UGameplayEffect> EffectClass = Rule.GameplayEffect.LoadSynchronous();

	if (!EffectClass
		|| !FMath::IsFinite(Rule.EffectLevel)
		|| Rule.EffectLevel < 1.0f)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[WHSetSynergy] Invalid GE or level. Id=%s"),
			*SynergyId.ToString());

		return false;
	}

	const UGameplayEffect* EffectCDO = EffectClass->GetDefaultObject<UGameplayEffect>();

		// 이번 시스템은 착용 조건이 유지되는 동안 적용하는 효과.
		// Instant 또는 주기형 GE는 해제 시 되돌릴 수 없으므로 받지 않음.
		// Stacking은 나중에 세트 GE 에셋 생성 시 직접 설정하는 것으로.(옵션 중복 적용 차단용)
	if (!EffectCDO
		|| EffectCDO->DurationPolicy != EGameplayEffectDurationType::Infinite
		|| EffectCDO->Period.GetValueAtLevel(Rule.EffectLevel) != 0.0f)
	{
		UE_LOG(LogTemp, Error,
		TEXT("[WHSetSynergy] GE must be Infinite / Period 0. Id=%s"),
			*SynergyId.ToString());

		return false;
	}

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(this);

	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(EffectClass, Rule.EffectLevel, Context);

	if (!Spec.IsValid())
	{
		return false;
	}

	for (const TPair<FGameplayTag, float>& Magnitude : Rule.SetByCallerMagnitudes)
	{
		if (!Magnitude.Key.IsValid() || !FMath::IsFinite(Magnitude.Value))
		{
			UE_LOG(LogTemp, Error, TEXT("[WHSetSynergy] Invalid SetByCaller. Id=%s"),
				*SynergyId.ToString());

			return false;
		}

		Spec.Data->SetSetByCallerMagnitude(
			Magnitude.Key,
			Magnitude.Key.GetTagName() == FName(TEXT("Data.Equipment.MoveSpeed"))
				? 1.f + Magnitude.Value * 0.01f : Magnitude.Value);
	}

	const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

	if (!Handle.IsValid() || !Handle.WasSuccessfullyApplied())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSetSynergy] Apply failed. Id=%s"), *SynergyId.ToString());

		return false;
	}

	ActiveEffects.Add(SynergyId, Handle);

	UE_LOG(LogTemp, Log, TEXT("[WHSetSynergy] Applied. Id=%s"), *SynergyId.ToString());

	return true;
}

void UWHSetSynergyComponent::RemoveSynergyEffect(FName SynergyId)
{
	FActiveGameplayEffectHandle Handle;

		// 먼저 기록에서 빼야 제거 과정의 재진입에도 안전.
	if (!ActiveEffects.RemoveAndCopyValue(SynergyId, Handle))
	{
		return;
	}

	if (UAbilitySystemComponent* ASC = AppliedAbilitySystem.Get())
	{
		ASC->RemoveActiveGameplayEffect(Handle);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHSetSynergy] Removed. Id=%s"), *SynergyId.ToString());
}

void UWHSetSynergyComponent::RemoveAllSynergyEffects()
{
	TArray<FName> EffectIds;
	ActiveEffects.GetKeys(EffectIds);

	for (const FName EffectId : EffectIds)
	{
		RemoveSynergyEffect(EffectId);
	}
}

FText UWHSetSynergyComponent::GetSetSynergyDisplayText() const
{
	if (!bEnableSetSynergy)
	{
		return FText::GetEmpty();
	}

	TArray<FString> Lines;

	for (const FWHSetSynergyStateStruct& State : SetSynergyStates)
	{
		if (!bShowSetSynergyPoints && !State.bActive)
		{
			continue;
		}

		if (bShowSetSynergyPoints && State.Points <= 0)
		{
			continue;
		}

		const FString Name =
			State.DisplayName.IsEmpty()
			? State.SynergyId.ToString()
			: State.DisplayName.ToString();

		FString Line = Name;

		if (bShowSetSynergyPoints)
		{
			const TCHAR* Status =
				State.bActive
				? TEXT("활성")
				: (State.Points >= State.RequiredPoints
					? TEXT("효과 미적용")
					: TEXT("미활성"));

			Line += FString::Printf(
				TEXT(" [%d/%d] %s"),
				State.Points,
				State.RequiredPoints,
				Status);
		}

		if (State.bActive && !State.Description.IsEmpty())
		{
			Line += TEXT(" : ") + State.Description.ToString();
		}

		Lines.Add(MoveTemp(Line));
	}

	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

FText UWHSetSynergyComponent::GetItemSetSynergyText(FName ItemId) const
{
	if (!bEnableSetSynergy || !bShowSetSynergyPoints || !GetOwner())
	{
		return FText::GetEmpty();
	}

	const UGridInventoryComponent* OwnerInventory =
		GetOwner()->FindComponentByClass<UGridInventoryComponent>();

	if (!OwnerInventory
		|| !IsValid(OwnerInventory->ItemDefinitions)
		|| !OwnerInventory->ItemDefinitions->GetRowStruct()
		|| !OwnerInventory->ItemDefinitions->GetRowStruct()->IsChildOf(
			FWHItemDefinitionRowStruct::StaticStruct()))
	{
		return FText::GetEmpty();
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		OwnerInventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
			ItemId,
			TEXT("WHSetSynergyItemText"),
			false);

	if (!ItemRow)
	{
		return FText::GetEmpty();
	}

	TArray<FName> PointIds;
	ItemRow->SetSynergyPoints.GetKeys(PointIds);

	PointIds.Sort(
		[](const FName& Left, const FName& Right)
		{
			return Left.LexicalLess(Right);
		});

	TArray<FString> Lines;

	for (const FName PointId : PointIds)
	{
		const int32 Points = ItemRow->SetSynergyPoints.FindRef(PointId);

		if (Points <= 0)
		{
			continue;
		}

		Lines.Add(FString::Printf(TEXT("%s +%d"), *PointId.ToString(), Points));
	}

	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}
