#include "WHRoomSpawnerScheduleComponent.h"

#include "GameFramework/Actor.h"
#include "WHRoomComponent.h"
#include "WHRoomMonsterSpawnerComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UWHRoomSpawnerScheduleComponent::UWHRoomSpawnerScheduleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRoomSpawnerScheduleComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;

	UWHRoomComponent* Room = GetOwner()->FindComponentByClass<UWHRoomComponent>();
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s requires a WHRoomComponent"), *GetName());
		return;
	}
	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
	HandleRoomStateChanged(Room);
}

void UWHRoomSpawnerScheduleComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSchedule();
	if (UWHRoomComponent* Room = RoomComponent.Get()) Room->OnRoomStateChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void UWHRoomSpawnerScheduleComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get()) return;
	if (Room->GetRoomState() == EWHRoomStateType::Active)
	{
		if (bStartWithRoom) StartSchedule();
	}
	else if (Room->GetRoomState() == EWHRoomStateType::Cleared)
	{
		StopSchedule();
	}
}

bool UWHRoomSpawnerScheduleComponent::ResolveSchedule()
{
	ResolvedSpawners.Reset();
	if (SpawnSchedule.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s has no schedule entries"), *GetName());
		return false;
	}

	TArray<UWHRoomMonsterSpawnerComponent*> RoomSpawners;
	GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(RoomSpawners);
	TArray<UWHRoomSpawnerScheduleComponent*> OtherSchedules;
	GetOwner()->GetComponents<UWHRoomSpawnerScheduleComponent>(OtherSchedules);
	TSet<FName> SeenNames;
	for (const FWHRoomSpawnerScheduleEntry& Entry : SpawnSchedule)
	{
		if (Entry.SpawnerComponentName.IsNone() || !FMath::IsFinite(Entry.StartDelaySeconds)
			|| Entry.StartDelaySeconds < 0.f || SeenNames.Contains(Entry.SpawnerComponentName))
		{
			UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s has an invalid or duplicate schedule entry"), *GetName());
			return false;
		}
		SeenNames.Add(Entry.SpawnerComponentName);

		for (const UWHRoomSpawnerScheduleComponent* Other : OtherSchedules)
		{
			if (!Other || Other == this) continue;
			for (const FWHRoomSpawnerScheduleEntry& OtherEntry : Other->SpawnSchedule)
			{
				if (OtherEntry.SpawnerComponentName == Entry.SpawnerComponentName)
				{
					UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s and %s both own spawner %s"),
						*GetName(), *Other->GetName(), *Entry.SpawnerComponentName.ToString());
					return false;
				}
			}
		}

		UWHRoomMonsterSpawnerComponent* Found = nullptr;
		for (UWHRoomMonsterSpawnerComponent* Spawner : RoomSpawners)
		{
			if (IsValid(Spawner) && Spawner->GetFName() == Entry.SpawnerComponentName)
			{
				Found = Spawner;
				break;
			}
		}
		if (!Found)
		{
			TArray<FString> AvailableNames;
			for (const UWHRoomMonsterSpawnerComponent* Spawner : RoomSpawners)
			{
				if (IsValid(Spawner)) AvailableNames.Add(Spawner->GetName());
			}
			UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s cannot find spawner '%s'. Available: %s"),
				*GetName(), *Entry.SpawnerComponentName.ToString(), *FString::Join(AvailableNames, TEXT(", ")));
			return false;
		}
		if (Found->bSpawnOnRoomStart || Found->bStartByTimedCombatRule || Found->GetSpawnerNumber() != 0
			|| Found->MinSpawnCount < 1 || Found->MaxSpawnCount < Found->MinSpawnCount)
		{
			UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s: '%s' needs SpawnOnRoomStart=false, StartByTimedCombatRule=false, SpawnerNumber=0, and a positive Min/Max count (actual: %d, %d, %d, %d, %d)"),
				*GetName(), *Found->GetName(), Found->bSpawnOnRoomStart, Found->bStartByTimedCombatRule,
				Found->GetSpawnerNumber(), Found->MinSpawnCount, Found->MaxSpawnCount);
			return false;
		}
		ResolvedSpawners.Add(Found);
	}
	return true;
}

bool UWHRoomSpawnerScheduleComponent::StartSchedule()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bStarted || bStopped || !RoomComponent.IsValid()
		|| RoomComponent->GetRoomState() != EWHRoomStateType::Active || !ResolveSchedule()) return false;

	bStarted = true;
	PendingStartCount = SpawnSchedule.Num();
	StartTimerHandles.SetNum(SpawnSchedule.Num());
	for (int32 Index = 0; Index < SpawnSchedule.Num(); ++Index)
	{
		if (bStopped || RoomComponent->GetRoomState() != EWHRoomStateType::Active) break;
		const float Delay = SpawnSchedule[Index].StartDelaySeconds;
		if (Delay <= 0.f)
		{
			StartEntry(Index);
		}
		else
		{
			FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &ThisClass::StartEntry, Index);
			GetWorld()->GetTimerManager().SetTimer(StartTimerHandles[Index], Delegate, Delay, false);
		}
	}
	return true;
}

void UWHRoomSpawnerScheduleComponent::StartEntry(int32 Index)
{
	if (bStopped || !bStarted || !ResolvedSpawners.IsValidIndex(Index) || !RoomComponent.IsValid()
		|| RoomComponent->GetRoomState() != EWHRoomStateType::Active) return;

	UWHRoomMonsterSpawnerComponent* Spawner = ResolvedSpawners[Index].Get();
	if (!Spawner || !Spawner->CanStartSpawning())
	{
		// Keep Kill All pending when an intended spawn could not start. StopSchedule can release it.
		UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s could not start entry %d (%s)"),
			*GetName(), Index, *SpawnSchedule[Index].SpawnerComponentName.ToString());
		return;
	}
	const int32 PreviousSpawnCount = Spawner->GetSpawnedMonsterRecords().Num();
	StartedSpawners.AddUnique(Spawner);
	Spawner->StartSpawning();
	if (Spawner->GetSpawnedMonsterRecords().Num() == PreviousSpawnCount && !Spawner->HasPendingWaves())
	{
		// A failed first wave must not quietly release the room's clear gate.
		UE_LOG(LogTemp, Error, TEXT("[RoomSpawnerSchedule] %s started %s but spawned no monsters"),
			*GetName(), *Spawner->GetName());
		return;
	}
	--PendingStartCount;
}

void UWHRoomSpawnerScheduleComponent::StopSchedule()
{
	if (bStopped) return;
	bStopped = true;
	if (UWorld* World = GetWorld())
	{
		for (FTimerHandle& Handle : StartTimerHandles) World->GetTimerManager().ClearTimer(Handle);
	}
	StartTimerHandles.Reset();
	PendingStartCount = 0;
	for (const TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>& Spawner : StartedSpawners)
	{
		if (Spawner.IsValid()) Spawner->StopSpawning();
	}
	StartedSpawners.Reset();
}

bool UWHRoomSpawnerScheduleComponent::HasPendingScheduledStarts() const
{
	return bBlockKillAllUntilAllStarted && !bStopped && RoomComponent.IsValid()
		&& RoomComponent->GetRoomState() == EWHRoomStateType::Active
		&& (!bStarted || PendingStartCount > 0);
}
