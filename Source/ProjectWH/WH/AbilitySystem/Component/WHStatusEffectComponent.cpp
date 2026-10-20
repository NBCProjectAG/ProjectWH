#include "WHStatusEffectComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/DataTable.h"
#include "GridInventoryComponent.h"
#include "GridInventoryTypes.h"
#include "Net/UnrealNetwork.h"
#include "WH/Item/Components/WHRelicComponent.h"

UWHStatusEffectComponent::UWHStatusEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHStatusEffectComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHStatusEffectComponent, StatusEffects);
}

void UWHStatusEffectComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	AbilitySystem = ASC;
	if (!ASC)
	{
		return;
	}

	ASC->OnActiveGameplayEffectAddedDelegateToSelf.AddUObject(this, &ThisClass::HandleEffectAdded);
	ASC->OnAnyGameplayEffectRemovedDelegate().AddUObject(this, &ThisClass::HandleEffectRemoved);
	for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const FActiveGameplayEffect* Effect = ASC->GetActiveGameplayEffect(Handle);
		if (Effect && Effect->Spec.Def && Effect->Spec.Def->FindComponent<UWHStatusEffectUIData>())
		{
			TrackEffect(Handle);
		}
	}
	Rebuild();
}

void UWHStatusEffectComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		ASC->OnActiveGameplayEffectAddedDelegateToSelf.RemoveAll(this);
		ASC->OnAnyGameplayEffectRemovedDelegate().RemoveAll(this);
	}
	if (UWHRelicComponent* RelicComponent = Relics.Get())
	{
		RelicComponent->OnRelicsChanged.RemoveDynamic(this, &ThisClass::HandleRelicsChanged);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHStatusEffectComponent::SetRelicSource(UWHRelicComponent* InRelics)
{
	if (!GetOwner()->HasAuthority() || Relics.Get() == InRelics)
	{
		return;
	}
	if (UWHRelicComponent* Old = Relics.Get())
	{
		Old->OnRelicsChanged.RemoveDynamic(this, &ThisClass::HandleRelicsChanged);
	}
	Relics = InRelics;
	if (InRelics)
	{
		InRelics->OnRelicsChanged.AddUniqueDynamic(this, &ThisClass::HandleRelicsChanged);
	}
	Rebuild();
}

void UWHStatusEffectComponent::HandleEffectAdded(UAbilitySystemComponent* Target, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle)
{
	if (Spec.Def && Spec.Def->FindComponent<UWHStatusEffectUIData>())
	{
		TrackEffect(Handle);
		Rebuild();
	}
}

void UWHStatusEffectComponent::HandleEffectRemoved(const FActiveGameplayEffect& Effect)
{
	if (TrackedEffects.Remove(Effect.Handle) > 0)
	{
		Rebuild();
	}
}

void UWHStatusEffectComponent::HandleStackChanged(FActiveGameplayEffectHandle Handle, int32 NewCount, int32 OldCount)
{
	Rebuild();
}

void UWHStatusEffectComponent::HandleTimeChanged(FActiveGameplayEffectHandle Handle, float NewStartTime, float NewDuration)
{
	Rebuild();
}

void UWHStatusEffectComponent::HandleRelicsChanged()
{
	Rebuild();
}

void UWHStatusEffectComponent::TrackEffect(FActiveGameplayEffectHandle Handle)
{
	UAbilitySystemComponent* ASC = AbilitySystem.Get();
	if (!ASC || TrackedEffects.Contains(Handle))
	{
		return;
	}
	TrackedEffects.Add(Handle);
	if (FOnActiveGameplayEffectStackChange* OnStack = ASC->OnGameplayEffectStackChangeDelegate(Handle))
	{
		OnStack->AddUObject(this, &ThisClass::HandleStackChanged);
	}
	if (FOnActiveGameplayEffectTimeChange* OnTime = ASC->OnGameplayEffectTimeChangeDelegate(Handle))
	{
		OnTime->AddUObject(this, &ThisClass::HandleTimeChanged);
	}
}

void UWHStatusEffectComponent::Rebuild()
{
	TArray<FWHStatusEffectStruct> NewEffects;

	if (const UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		for (const FActiveGameplayEffectHandle& Handle : TrackedEffects)
		{
			const FActiveGameplayEffect* Effect = ASC->GetActiveGameplayEffect(Handle);
			if (!Effect || Effect->IsPendingRemove)
			{
				continue;
			}
			const UGameplayEffect* Def = Effect->Spec.Def;
			const UWHStatusEffectUIData* UIData = Def->FindComponent<UWHStatusEffectUIData>();

			FWHStatusEffectStruct Entry;
			Entry.Icon = UIData->Icon;
			Entry.Type = UIData->Type;
			// GetStackingType()은 5.7에서 DLL export가 빠져 있어 필드를 직접 읽는다
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			const bool bStackable = Def->StackingType != EGameplayEffectStackingType::None;
			PRAGMA_ENABLE_DEPRECATION_WARNINGS
			// 1스택은 아이콘만 (숫자는 2부터)
			Entry.StackCount = bStackable && Effect->Spec.GetStackCount() > 1 ? Effect->Spec.GetStackCount() : 0;
			Entry.StartServerTime = Effect->StartServerWorldTime;
			Entry.Duration = FMath::Max(Effect->GetDuration(), 0.f);

			// 같은 아이콘이 여러 번 걸리면 (스택 안 쌓는 GE 중복 등) 한 칸으로: 스택은 합치고 시간은 늦게 끝나는 쪽
			FWHStatusEffectStruct* Existing = NewEffects.FindByPredicate([&Entry](const FWHStatusEffectStruct& Other)
			{
				return Other.Icon == Entry.Icon && Other.Type == Entry.Type;
			});
			if (!Existing)
			{
				NewEffects.Add(Entry);
				continue;
			}
			Existing->StackCount += Entry.StackCount;
			const bool bExistingInfinite = Existing->Duration <= 0.f;
			const bool bEntryEndsLater = Entry.StartServerTime + Entry.Duration > Existing->StartServerTime + Existing->Duration;
			if (!bExistingInfinite && (Entry.Duration <= 0.f || bEntryEndsLater))
			{
				Existing->StartServerTime = Entry.StartServerTime;
				Existing->Duration = Entry.Duration;
			}
		}
	}

	if (const UWHRelicComponent* RelicComponent = Relics.Get())
	{
		const UGridInventoryComponent* Inventory = RelicComponent->GetOwner()->FindComponentByClass<UGridInventoryComponent>();
		const UDataTable* Definitions = Inventory ? Inventory->ItemDefinitions.Get() : nullptr;
		for (const FWHRelicEntry& Relic : RelicComponent->GetRelics())
		{
			const bool bUsedUp = Relic.RemainingActivations != INDEX_NONE && Relic.RemainingActivations <= 0;
			const FGridItemDefinition* Row = Definitions
				? Definitions->FindRow<FGridItemDefinition>(Relic.DefinitionId, TEXT("StatusEffect"), false)
				: nullptr;
			if (Relic.EquippedSlotIndex == INDEX_NONE || bUsedUp || !Row)
			{
				continue;
			}

			FWHStatusEffectStruct Entry;
			Entry.Icon = Row->Icon;
			Entry.Type = EWHStatusEffectType::Buff;
			Entry.StackCount = Relic.RemainingActivations != INDEX_NONE ? Relic.RemainingActivations : 0;
			NewEffects.Add(Entry);
		}
	}

	if (NewEffects != StatusEffects)
	{
		StatusEffects = MoveTemp(NewEffects);
		BroadcastChanged();
	}
}

void UWHStatusEffectComponent::OnRep_StatusEffects()
{
	BroadcastChanged();
}

void UWHStatusEffectComponent::BroadcastChanged()
{
	++ChangeVersion;
	OnStatusEffectsChanged.Broadcast();
}
