#include "WHBossMonsterBase.h"

#include "Engine/TriggerBox.h"
#include "GameFramework/PlayerState.h"
#include "WH/Characters/WHCharacter.h"

void AWHBossMonsterBase::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		BindTargetArea();
	}
}

void AWHBossMonsterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTargetArea();
	Super::EndPlay(EndPlayReason);
}

void AWHBossMonsterBase::SetTargetArea(ATriggerBox* InTargetArea)
{
	if (!HasAuthority() || TargetArea == InTargetArea)
	{
		return;
	}
	TargetArea = InTargetArea;
	BindTargetArea();
}

void AWHBossMonsterBase::UnbindTargetArea()
{
	if (ATriggerBox* Area = BoundTargetArea.Get())
	{
		Area->OnActorBeginOverlap.RemoveDynamic(this, &AWHBossMonsterBase::HandleAreaBeginOverlap);
		Area->OnActorEndOverlap.RemoveDynamic(this, &AWHBossMonsterBase::HandleAreaEndOverlap);
	}
	BoundTargetArea.Reset();
}

void AWHBossMonsterBase::BindTargetArea()
{
	if (BoundTargetArea.Get() == TargetArea.Get())
	{
		return;
	}
	UnbindTargetArea();
	PlayersInEntryOrder.Reset();
	bRandomTargetSelectionRequested = false;
	if (IsValid(TargetArea))
	{
		BoundTargetArea = TargetArea;
		TargetArea->OnActorBeginOverlap.AddUniqueDynamic(this, &AWHBossMonsterBase::HandleAreaBeginOverlap);
		TargetArea->OnActorEndOverlap.AddUniqueDynamic(this, &AWHBossMonsterBase::HandleAreaEndOverlap);

		// 연결 시점에 이미 겹친 액터도 이후 입장자보다 먼저 등록.
		TArray<AActor*> ExistingPlayers;
		TargetArea->GetOverlappingActors(ExistingPlayers, AWHCharacter::StaticClass());
		// 이미 영역 안에 있어 입장 순서를 모르는 플레이어들은 무작위로 섞는다.
		for (int32 Index = ExistingPlayers.Num() - 1; Index > 0; --Index)
		{
			const int32 RandomIndex = FMath::RandRange(0, Index);
			ExistingPlayers.Swap(Index, RandomIndex);
		}
		for (AActor* Actor : ExistingPlayers)
		{
			PlayersInEntryOrder.AddUnique(CastChecked<AWHCharacter>(Actor));
		}
	}
}

void AWHBossMonsterBase::HandleAreaBeginOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	if (HasAuthority() && OverlappedActor == TargetArea)
	{
		if (AWHCharacter* Player = Cast<AWHCharacter>(OtherActor))
		{
			PlayersInEntryOrder.AddUnique(Player);
		}
	}
}

void AWHBossMonsterBase::HandleAreaEndOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	if (HasAuthority() && OverlappedActor == TargetArea)
	{
		if (AWHCharacter* Player = Cast<AWHCharacter>(OtherActor))
		{
			PlayersInEntryOrder.Remove(Player);
		}
	}
}

void AWHBossMonsterBase::GetTargetCandidates(TArray<AWHCharacter*>& OutCandidates)
{
	OutCandidates.Reset();
	if (!HasAuthority())
	{
		return;
	}
	BindTargetArea();
	if (!IsValid(TargetArea))
	{
		return;
	}

	TArray<AActor*> OverlappingPlayers;
	TargetArea->GetOverlappingActors(OverlappingPlayers, AWHCharacter::StaticClass());
	PlayersInEntryOrder.RemoveAll([&](const TWeakObjectPtr<AWHCharacter>& Player)
	{
		return !Player.IsValid() || !OverlappingPlayers.Contains(Player.Get());
	});
	
	// 입장 기록에 없는 플레이어들을 보충할 때는 무작위 순서를 사용
	for (int32 Index = OverlappingPlayers.Num() - 1; Index > 0; --Index)
	{
		const int32 RandomIndex = FMath::RandRange(0, Index);
		OverlappingPlayers.Swap(Index, RandomIndex);
	}
	for (AActor* Actor : OverlappingPlayers)
	{
		PlayersInEntryOrder.AddUnique(CastChecked<AWHCharacter>(Actor));
	}

	for (const TWeakObjectPtr<AWHCharacter>& Entry : PlayersInEntryOrder)
	{
		AWHCharacter* Player = Entry.Get();
		const APlayerState* State = IsValid(Player) ? Player->GetPlayerState() : nullptr;
		if (IsValid(Player) && Player->IsPlayerControlled() && !Player->IsDead()
			&& IsValid(State) && !State->IsInactive() && !State->IsOnlyASpectator())
		{
			OutCandidates.Add(Player);
		}
	}
}

void AWHBossMonsterBase::RequestRandomTargetSelection()
{
	if (HasAuthority() && !IsDead())
	{
		bRandomTargetSelectionRequested = true;
	}
}

bool AWHBossMonsterBase::ConsumeRandomTargetSelectionRequest()
{
	const bool bRequested = bRandomTargetSelectionRequested;
	bRandomTargetSelectionRequested = false;
	return bRequested;
}

