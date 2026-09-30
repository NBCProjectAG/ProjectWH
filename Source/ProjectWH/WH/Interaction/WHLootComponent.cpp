#include "WHLootComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GridInventoryComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/WHGameState.h"
#include "WHTreasureChest.h"

namespace
{
	constexpr float AutoLootCheckInterval = 0.25f;

	FGameplayTag GetDeadTag()
	{
		return FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	}

	bool IsActorDead(const AActor* Actor)
	{
		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor);
		const FGameplayTag DeadTag = GetDeadTag();
		return ASC && DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag);
	}
}

UWHLootComponent::UWHLootComponent()
{
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHLoot", "Loot", "루팅");
}

void UWHLootComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHLootComponent, bLootable);
	DOREPLIFETIME(UWHLootComponent, FinishedLooters);
}

void UWHLootComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	if (bUseRunSeed)
	{
		if (AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>())
		{
			SeedContentIndex = GS->ClaimContentIndex(TEXT("SeededLoot"));
		}
	}

	if (bLootableFromStart)
	{
		BecomeLootable();
		return;
	}

	// 주인의 사망 태그로 루팅 시작 (몬스터 C++을 건드리지 않기 위해 태그만 본다)
	if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
	{
		const FGameplayTag DeadTag = GetDeadTag();
		if (DeadTag.IsValid())
		{
			DeadTagHandle = ASC->RegisterGameplayTagEvent(DeadTag, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &UWHLootComponent::HandleOwnerDeadTagChanged);
		}
	}

	if (IsActorDead(GetOwner()))
	{
		BecomeLootable();
	}
}

void UWHLootComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DeadTagHandle.IsValid())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
		{
			ASC->RegisterGameplayTagEvent(GetDeadTag(), EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
		}
		DeadTagHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoLootTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UWHLootComponent::HandleOwnerDeadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		BecomeLootable();
	}
}

void UWHLootComponent::BecomeLootable()
{
	if (bLootable)
	{
		return;
	}
	bLootable = true;
	GetOwner()->ForceNetUpdate();

	if (AutoLootRadius <= 0.0f)
	{
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(AutoLootTimerHandle, this, &UWHLootComponent::TickAutoLoot, AutoLootCheckInterval, true);
}

bool UWHLootComponent::CanInteract(const APawn* Instigator) const
{
	const APlayerState* PS = Instigator ? Instigator->GetPlayerState() : nullptr;
	return bLootable && PS && !FinishedLooters.Contains(PS);
}

void UWHLootComponent::Interact(APawn* Instigator)
{
	Loot(Instigator, false);
}

void UWHLootComponent::Loot(APawn* Looter, bool bAuto)
{
	if (!GetOwner()->HasAuthority() || !CanInteract(Looter))
	{
		return;
	}

	APlayerState* PS = Looter->GetPlayerState();
	UGridInventoryComponent* Inventory = PS->FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHLoot] %s has no GridInventoryComponent on PlayerState"), *GetNameSafe(PS));
		return;
	}

	// 개인 루팅: 이 플레이어가 처음 루팅할 때 자기 몫을 굴린다
	TMap<FName, int32>* Items = PendingLoot.Find(PS);
	if (!Items)
	{
		Items = &PendingLoot.Add(PS);

		// 시드 콘텐츠면 (이 상자 순번, 파티 자리)로 고정된 난수 — 누가 먼저 열든 각자 몫은 같다
		AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS);
		const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
		FRandomStream Stream = (SeedContentIndex != INDEX_NONE && GS)
			? GS->MakeRunStream(TEXT("SeededLoot"), SeedContentIndex, WHPS ? WHPS->GetPartySlot() : 0)
			: FRandomStream(FMath::Rand());

		for (const FWHLootEntryStruct& Entry : LootTable)
		{
			if (!Entry.ItemId.IsNone() && Stream.FRand() <= Entry.DropChance)
			{
				Items->FindOrAdd(Entry.ItemId) += Stream.RandRange(Entry.MinCount, FMath::Max(Entry.MinCount, Entry.MaxCount));
			}
		}

		// 골드는 인벤토리 칸을 안 쓰니 굴리자마자 바로 준다
		if (WHPS)
		{
			WHPS->AddGold(Stream.RandRange(GoldMin, FMath::Max(GoldMin, GoldMax)));
			if (GetOwner()->IsA<AWHTreasureChest>())
			{
				WHPS->AddStat(EWHStatType::ChestsOpened);
			}
		}
	}

	FName NotFitItemId;
	for (auto It = Items->CreateIterator(); It; ++It)
	{
		const FGridAddResult Result = Inventory->AddItem(It.Key(), It.Value());
		if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
		{
			WHPS->RecordItemAcquired(It.Key(), Result.Added);
		}
		It.Value() = Result.Remaining;
		if (It.Value() <= 0)
		{
			It.RemoveCurrent();
		}
		else
		{
			NotFitItemId = It.Key();
		}
	}

	// 골드는 이미 들어갔고 안 들어간 아이템만 남는다. 자동 루팅은 계속 재시도하므로 알림 반복은 PlayerState가 막는다.
	if (!NotFitItemId.IsNone())
	{
		if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
		{
			WHPS->NotifyInventoryFull(NotFitItemId, !bAuto);
		}
	}

	// 다 가져갔으면 이 플레이어에겐 더 이상 대상이 아니다. 인벤토리가 가득 차서 남은 게 있으면 다시 F로 가져갈 수 있다.
	if (Items->Num() == 0)
	{
		PendingLoot.Remove(PS);
		FinishedLooters.Add(PS);
		GetOwner()->ForceNetUpdate();
	}
}

void UWHLootComponent::TickAutoLoot()
{
	bool bAllFinished = true;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const AWHPlayerState* PS = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;
		if (!Pawn || !PS || FinishedLooters.Contains(PS))
		{
			continue;
		}
		bAllFinished = false;

		const float Dist = FVector::Dist(Pawn->GetActorLocation(), GetOwner()->GetActorLocation()) - GetOwner()->GetSimpleCollisionRadius();
		if (PS->IsAutoLootEnabled() && !IsActorDead(Pawn) && Dist <= AutoLootRadius)
		{
			Loot(Pawn, true);
		}
	}

	// 지금 접속한 전원이 다 가져갔으면 더 볼 필요 없다
	if (bAllFinished)
	{
		GetWorld()->GetTimerManager().ClearTimer(AutoLootTimerHandle);
	}
}
