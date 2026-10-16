#include "WHRandomFloorTrapController.h"

#include "WHContinuousFloorTrap.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SceneComponent.h"
#include "TimerManager.h"

AWHRandomFloorTrapController::AWHRandomFloorTrapController()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
}

void AWHRandomFloorTrapController::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}

	AActor* RoomActor = RoomActorOverride ? RoomActorOverride.Get() : GetParentActor();
	if (!RoomActor)
	{
		RoomActor = GetOwner();
	}
	if (UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr)
	{
		BindToRoom(Room);
	}
}

void AWHRandomFloorTrapController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		StopSequence();
	}
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomCombatStarted.RemoveAll(this);
		Room->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRandomFloorTrapController::BindToRoom(UWHRoomComponent* Room)
{
	if (!HasAuthority() || !IsValid(Room) || !Room->GetOwner() || !Room->GetOwner()->HasAuthority())
	{
		return;
	}
	if (UWHRoomComponent* Previous = RoomComponent.Get())
	{
		Previous->OnRoomStateChanged.RemoveAll(this);
		Previous->OnRoomCombatStarted.RemoveAll(this);
		Previous->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	StopSequence();
	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &AWHRandomFloorTrapController::HandleRoomStateChanged);
	Room->OnRoomCombatStarted.AddUObject(this, &AWHRandomFloorTrapController::HandleCombatStarted);
	Room->OnRoomSpawnerGroupSelected.AddUObject(this, &AWHRandomFloorTrapController::HandleSpawnerGroupSelected);
	HandleRoomStateChanged(Room);
}

void AWHRandomFloorTrapController::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get())
	{
		return;
	}
	if (Room->GetRoomState() != EWHRoomStateType::Active)
	{
		StopSequence();
		return;
	}
	if ((StartTrigger == EWHRandomFloorTrapStartTrigger::CombatStarted && Room->HasCombatStarted())
		|| (StartTrigger == EWHRandomFloorTrapStartTrigger::SpawnerGroupSelected
			&& SpawnerGroupNumber > 0 && Room->GetSelectedSpawnerNumber() == SpawnerGroupNumber))
	{
		StartSequence();
	}
}

void AWHRandomFloorTrapController::HandleCombatStarted(UWHRoomComponent* Room)
{
	if (Room == RoomComponent.Get() && StartTrigger == EWHRandomFloorTrapStartTrigger::CombatStarted)
	{
		StartSequence();
	}
}

void AWHRandomFloorTrapController::HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber)
{
	if (Room == RoomComponent.Get() && StartTrigger == EWHRandomFloorTrapStartTrigger::SpawnerGroupSelected
		&& SpawnerGroupNumber > 0 && SpawnerGroupNumber == SelectedNumber)
	{
		StartSequence();
	}
}

void AWHRandomFloorTrapController::CollectCandidates()
{
	AvailableTraps.Reset();
	UWHRoomComponent* Room = RoomComponent.Get();
	AActor* RoomActor = Room ? Room->GetOwner() : nullptr;
	if (!IsValid(RoomActor))
	{
		return;
	}

	TArray<UChildActorComponent*> ChildComponents;
	RoomActor->GetComponents<UChildActorComponent>(ChildComponents);
	for (UChildActorComponent* Child : ChildComponents)
	{
		if (!IsValid(Child) || (!CandidateComponentTag.IsNone() && !Child->ComponentHasTag(CandidateComponentTag)))
		{
			continue;
		}
		AWHContinuousFloorTrap* Trap = Cast<AWHContinuousFloorTrap>(Child->GetChildActor());
		if (IsValid(Trap) && Trap->GetTrapPhase() == EWHTrapPhase::Inactive)
		{
			AvailableTraps.Add(Trap);
		}
	}
}

void AWHRandomFloorTrapController::StartSequence()
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (!HasAuthority() || bSequenceRunning || !IsValid(Room) || Room->GetRoomState() != EWHRoomStateType::Active)
	{
		return;
	}

	CollectCandidates();
	if (AvailableTraps.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRandomFloorTrap] %s found no inactive floor traps in %s"),
			*GetName(), *GetNameSafe(Room->GetOwner()));
		return;
	}

	bSequenceRunning = true;
	if (FirstActivationDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(ActivationTimerHandle, this,
			&AWHRandomFloorTrapController::ActivateStep, FirstActivationDelay, false);
	}
	else
	{
		ActivateStep();
	}
}

void AWHRandomFloorTrapController::ActivateStep()
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (!HasAuthority() || !bSequenceRunning || !IsValid(Room) || Room->GetRoomState() != EWHRoomStateType::Active)
	{
		StopSequence();
		return;
	}

	const int32 Remaining = MaxActiveTraps > 0 ? FMath::Max(0, MaxActiveTraps - ActivatedTraps.Num()) : MAX_int32;
	const int32 Count = FMath::Min3(FMath::Max(1, TrapsPerStep), Remaining, AvailableTraps.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Pick = FMath::RandRange(0, AvailableTraps.Num() - 1);
		TWeakObjectPtr<AWHContinuousFloorTrap> Selected = AvailableTraps[Pick];
		AvailableTraps.RemoveAtSwap(Pick);
		if (AWHContinuousFloorTrap* Trap = Selected.Get())
		{
			Trap->StartTrap();
			if (Trap->GetTrapPhase() == EWHTrapPhase::Warning || Trap->GetTrapPhase() == EWHTrapPhase::Active)
			{
				ActivatedTraps.Add(Trap);
			}
		}
	}

	if (AvailableTraps.IsEmpty() || (MaxActiveTraps > 0 && ActivatedTraps.Num() >= MaxActiveTraps))
	{
		GetWorldTimerManager().ClearTimer(ActivationTimerHandle);
	}
	else
	{
		GetWorldTimerManager().SetTimer(ActivationTimerHandle, this,
			&AWHRandomFloorTrapController::ActivateStep, FMath::Max(0.05f, ActivationInterval), false);
	}
}

void AWHRandomFloorTrapController::StopSequence()
{
	if (!HasAuthority())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(ActivationTimerHandle);
	for (const TWeakObjectPtr<AWHContinuousFloorTrap>& Trap : ActivatedTraps)
	{
		if (Trap.IsValid())
		{
			Trap->StopTrap();
		}
	}
	ActivatedTraps.Reset();
	AvailableTraps.Reset();
	bSequenceRunning = false;
}
