#include "WHRoomClearRule.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "WHRoomComponent.h"
#include "WHRoomMonsterSpawnerComponent.h"
#include "WHRoomSpawnerScheduleComponent.h"
#include "WHRoomSpotMonsterSpawnerComponent.h"
#include "WHRoomSpotComponent.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "TimerManager.h"

namespace
{
	constexpr float RuleCheckInterval = 0.25f;

	bool IsMonsterAlive(const AActor* Monster)
	{
		if (!IsValid(Monster))
		{
			return false;
		}
		const AWHMonsterCharacterBase* WHMonster = Cast<AWHMonsterCharacterBase>(Monster);
		return !WHMonster || !WHMonster->IsDead();
	}
}

void UWHRoomClearRule::BeginRule_Implementation()
{
}

void UWHRoomClearRule::EndRule_Implementation()
{
}

UWHRoomComponent* UWHRoomClearRule::GetRoom() const
{
	return Cast<UWHRoomComponent>(GetOuter());
}

UWorld* UWHRoomClearRule::GetWorld() const
{
	// CDO/에디터에선 Outer가 컴포넌트가 아니다 — 그땐 null이어야 BP 에디터가 월드 함수를 막는다
	const UWHRoomComponent* Room = GetRoom();
	return Room && !HasAnyFlags(RF_ClassDefaultObject) ? Room->GetWorld() : nullptr;
}

// ── KillAll ──

void UWHRoomClearRule_KillAll::BeginRule_Implementation()
{
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UWHRoomClearRule_KillAll::CheckMonsters, RuleCheckInterval, true);
	CheckMonsters();
}

void UWHRoomClearRule_KillAll::EndRule_Implementation()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}
}

void UWHRoomClearRule_KillAll::CheckMonsters()
{
	UWHRoomComponent* Room = GetRoom();
	if (Room->HasPendingSpawnerChoice())
	{
		return;
	}
	TArray<UWHRoomSpawnerScheduleComponent*> Schedules;
	Room->GetOwner()->GetComponents<UWHRoomSpawnerScheduleComponent>(Schedules);
	for (const UWHRoomSpawnerScheduleComponent* Schedule : Schedules)
	{
		if (IsValid(Schedule) && Schedule->HasPendingScheduledStarts()) return;
	}
	if (Room->GetLivingRoomMonsters().Num() > 0)
	{
		return;
	}
	TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
	Room->GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);
	for (const UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
	{
		if (Spawner->HasPendingWaves())
		{
			return;
		}
	}
	TArray<UWHRoomSpotMonsterSpawnerComponent*> SpotSpawners;
	Room->GetOwner()->GetComponents<UWHRoomSpotMonsterSpawnerComponent>(SpotSpawners);
	for (const UWHRoomSpotMonsterSpawnerComponent* Spawner : SpotSpawners)
	{
		if (IsValid(Spawner) && Spawner->HasPendingActivation())
		{
			return;
		}
	}
	Room->ClearRoom();
}

// ── KillBoss ──

void UWHRoomClearRule_KillBoss::BeginRule_Implementation()
{
	UWHRoomComponent* Room = GetRoom();
	const ADungeonRoomBase* RoomActor = Cast<ADungeonRoomBase>(Room->GetOwner());
	if (!BossClass || !RoomActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHRoom] %s: KillBoss rule has no BossClass — clearing the room"), *GetNameSafe(Room->GetOwner()));
		Room->ClearRoom();
		return;
	}

	const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(RoomActor, EWHRoomSpotType::Boss);
	const FTransform SpawnTransform = Spots.Num() > 0
		? Spots[0]->GetComponentTransform()
		: FTransform(RoomActor->GetActorRotation(), RoomActor->GetActorTransform().TransformPosition(FVector(RoomActor->RoomDimensions.Depth * 0.5f, 0.f, 0.f)));

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AWHMonsterCharacterBase* SpawnedBoss = GetWorld()->SpawnActor<AWHMonsterCharacterBase>(BossClass,
		SpawnTransform.GetLocation() + FVector(0.f, 0.f, 100.f), SpawnTransform.Rotator(), Params);
	Boss = SpawnedBoss;
	Room->RegisterRoomMonster(SpawnedBoss);
	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s: boss %s appeared"), *GetNameSafe(RoomActor), *GetNameSafe(SpawnedBoss));

	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &UWHRoomClearRule_KillBoss::CheckBoss, RuleCheckInterval, true);
}

void UWHRoomClearRule_KillBoss::EndRule_Implementation()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}
}

void UWHRoomClearRule_KillBoss::CheckBoss()
{
	AWHMonsterCharacterBase* BossActor = Boss.Get();
	if (IsMonsterAlive(BossActor))
	{
		return;
	}

	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyBossDefeated(BossActor);
	}
	GetRoom()->ClearRoom();
}

// ── TimedCombat ──

void UWHRoomClearRule_TimedCombat::BeginRule_Implementation()
{
	UWHRoomComponent* Room = GetRoom();
	if (!Room || !Room->GetOwner())
	{
		return;
	}

	bChallengeStarted = false;
	bSpawnerStartFailed = false;
	bHasMonsterObjective = false;
	bRuleBegun = true;
	bStartRequested = false;
	ChallengeSpawners.Reset();

	TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
	Room->GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);
	for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
	{
		if (Spawner && Spawner->bStartByTimedCombatRule)
		{
			ChallengeSpawners.Add(Spawner);
			if (Spawner->GetSpawnerNumber() != 0)
			{
				UE_LOG(LogTemp, Warning, TEXT("[WHRoom] %s: %s has a choice number; a choice object can start it before the preparation delay"),
					*GetNameSafe(Room->GetOwner()), *GetNameSafe(Spawner));
			}
		}
	}
	bHasMonsterObjective = !ChallengeSpawners.IsEmpty() || !Room->GetRoomMonsters().IsEmpty();

	if (!bStartOnInteraction)
	{
		StartPreparation();
	}
}

void UWHRoomClearRule_TimedCombat::EndRule_Implementation()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PreparationTimerHandle);
		World->GetTimerManager().ClearTimer(TimeLimitTimerHandle);
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}
	ChallengeSpawners.Reset();
	bChallengeStarted = false;
	bSpawnerStartFailed = false;
	bHasMonsterObjective = false;
	bRuleBegun = false;
	bStartRequested = false;
}

bool UWHRoomClearRule_TimedCombat::CanStartFromInteraction() const
{
	const UWHRoomComponent* Room = GetRoom();
	return bStartOnInteraction && !bStartRequested && Room
		&& Room->GetRoomState() == EWHRoomStateType::Active;
}

bool UWHRoomClearRule_TimedCombat::TryStartFromInteraction()
{
	if (!bRuleBegun || !CanStartFromInteraction())
	{
		return false;
	}
	bStartRequested = true;
	StartChallenge();
	return true;
}

void UWHRoomClearRule_TimedCombat::StartPreparation()
{
	if (bStartRequested)
	{
		return;
	}
	bStartRequested = true;
	if (PreparationDuration <= 0.f)
	{
		StartChallenge();
	}
	else
	{
		GetWorld()->GetTimerManager().SetTimer(PreparationTimerHandle, this,
			&UWHRoomClearRule_TimedCombat::StartChallenge, PreparationDuration, false);
	}
}

void UWHRoomClearRule_TimedCombat::StartChallenge()
{
	UWHRoomComponent* Room = GetRoom();
	if (!Room || Room->GetRoomState() != EWHRoomStateType::Active || bChallengeStarted)
	{
		return;
	}

	bChallengeStarted = true;
	Room->SetCompletionButtonsEnabled(EWHRoomCompletionResultType::GiveUp, false);
	for (const TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>& Spawner : ChallengeSpawners)
	{
		if (UWHRoomMonsterSpawnerComponent* ValidSpawner = Spawner.Get())
		{
			if (ValidSpawner->CanStartSpawning())
			{
				ValidSpawner->StartSpawning();
			}
			else
			{
				bSpawnerStartFailed = true;
				UE_LOG(LogTemp, Error, TEXT("[WHRoom] %s: Timed Combat could not start spawner %s"),
					*GetNameSafe(Room->GetOwner()), *GetNameSafe(ValidSpawner));
			}
		}
		else
		{
			bSpawnerStartFailed = true;
		}
	}
	GetWorld()->GetTimerManager().SetTimer(TimeLimitTimerHandle, this,
		&UWHRoomClearRule_TimedCombat::HandleTimeExpired, FMath::Max(TimeLimit, 0.1f), false);
	GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this,
		&UWHRoomClearRule_TimedCombat::CheckMonsters, RuleCheckInterval, true);
	CheckMonsters();
}

void UWHRoomClearRule_TimedCombat::CheckMonsters()
{
	UWHRoomComponent* Room = GetRoom();
	if (!bChallengeStarted || bSpawnerStartFailed || !bHasMonsterObjective || !Room
		|| Room->GetRoomState() != EWHRoomStateType::Active
		|| !Room->GetLivingRoomMonsters().IsEmpty())
	{
		return;
	}
	TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
	Room->GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);
	for (const UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
	{
		if (Spawner && Spawner->HasPendingWaves())
		{
			return;
		}
	}

	GetWorld()->GetTimerManager().ClearTimer(CheckTimerHandle);
	Room->ClearRoom();
}

void UWHRoomClearRule_TimedCombat::HandleTimeExpired()
{
	if (UWHRoomComponent* Room = GetRoom(); Room && Room->GetRoomState() == EWHRoomStateType::Active)
	{
		Room->CompleteRoom(EWHRoomCompletionResultType::TimedOut);
	}
}
