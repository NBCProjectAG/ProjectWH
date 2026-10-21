#include "WHStatusEffectComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GridInventoryComponent.h"
#include "GridInventoryTypes.h"
#include "Net/UnrealNetwork.h"
#include "WH/Item/Components/WHRelicComponent.h"

bool FWHStatusEffectSourceStruct::operator==(const FWHStatusEffectSourceStruct& Other) const
{
	return Effect == Other.Effect && RelicId == Other.RelicId && StackCount == Other.StackCount
		&& StartServerTime == Other.StartServerTime && Duration == Other.Duration;
}

UWHStatusEffectComponent::UWHStatusEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHStatusEffectComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHStatusEffectComponent, Sources);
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
	// 서버는 UI 데이터를 못 보므로 걸린 GE를 다 보내고, 아이콘 없는 GE는 클라가 거른다
	for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		TrackEffect(Handle);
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
	TrackEffect(Handle);
	Rebuild();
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
	TArray<FWHStatusEffectSourceStruct> NewSources;

	if (const UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		for (const FActiveGameplayEffectHandle& Handle : TrackedEffects)
		{
			const FActiveGameplayEffect* Effect = ASC->GetActiveGameplayEffect(Handle);
			if (!Effect || Effect->IsPendingRemove || !Effect->Spec.Def)
			{
				continue;
			}
			const UGameplayEffect* Def = Effect->Spec.Def;

			FWHStatusEffectSourceStruct Entry;
			Entry.Effect = Def->GetClass();
			// GetStackingType()은 5.7에서 DLL export가 빠져 있어 필드를 직접 읽는다
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			const bool bStackable = Def->StackingType != EGameplayEffectStackingType::None;
			PRAGMA_ENABLE_DEPRECATION_WARNINGS
			Entry.StackCount = bStackable ? Effect->Spec.GetStackCount() : 0;
			Entry.StartServerTime = Effect->StartServerWorldTime;
			Entry.Duration = FMath::Max(Effect->GetDuration(), 0.f);
			NewSources.Add(Entry);
		}
	}

	if (const UWHRelicComponent* RelicComponent = Relics.Get())
	{
		for (const FWHRelicEntry& Relic : RelicComponent->GetRelics())
		{
			const bool bUsedUp = Relic.RemainingActivations != INDEX_NONE && Relic.RemainingActivations <= 0;
			if (Relic.EquippedSlotIndex == INDEX_NONE || bUsedUp)
			{
				continue;
			}

			FWHStatusEffectSourceStruct Entry;
			Entry.RelicId = Relic.DefinitionId;
			Entry.StackCount = Relic.RemainingActivations != INDEX_NONE ? Relic.RemainingActivations : 0;
			NewSources.Add(Entry);
		}
	}

	if (NewSources != Sources)
	{
		Sources = MoveTemp(NewSources);
		// 리슨 서버·스탠드얼론은 자기 화면도 그린다
		if (GetNetMode() != NM_DedicatedServer)
		{
			RefreshDisplay();
		}
	}
}

void UWHStatusEffectComponent::OnRep_Sources()
{
	RefreshDisplay();
}

void UWHStatusEffectComponent::RefreshDisplay()
{
	// 유물 아이콘은 그 플레이어 인벤토리의 아이템 정의에서 찾는다 (정의 테이블은 컴포넌트 기본값이라 모든 클라에 있다)
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerState* PS = Pawn ? Pawn->GetPlayerState() : nullptr;
	UGridInventoryComponent* Inventory = PS ? PS->FindComponentByClass<UGridInventoryComponent>() : nullptr;

	TArray<FWHStatusEffectStruct> NewEffects;
	for (const FWHStatusEffectSourceStruct& Source : Sources)
	{
		FWHStatusEffectStruct Entry;
		if (Source.Effect)
		{
			const UWHStatusEffectUIData* UIData = GetDefault<UGameplayEffect>(Source.Effect)->FindComponent<UWHStatusEffectUIData>();
			if (!UIData)
			{
				continue;
			}
			Entry.Icon = UIData->Icon;
			Entry.Type = UIData->Type;
			// 1스택은 아이콘만 (숫자는 2부터)
			Entry.StackCount = UIData->bShowStackCount && Source.StackCount > 1 ? Source.StackCount : 0;
			Entry.StartServerTime = Source.StartServerTime;
			Entry.Duration = Source.Duration;
		}
		else
		{
			FGridItemDefinition Definition;
			if (!Inventory || !Inventory->ResolveDefinition(Source.RelicId, Definition))
			{
				continue;
			}
			Entry.Icon = Definition.Icon;
			Entry.Type = EWHStatusEffectType::Buff;
			Entry.StackCount = Source.StackCount;
		}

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

	if (NewEffects != StatusEffects)
	{
		StatusEffects = MoveTemp(NewEffects);
		++ChangeVersion;
		OnStatusEffectsChanged.Broadcast();
	}
}
