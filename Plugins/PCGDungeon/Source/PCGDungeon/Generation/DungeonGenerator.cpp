#include "Generation/DungeonGenerator.h"
#include "PCGDungeon.h"
#include "Rooms/DungeonRoomBase.h"
#include "Connectors/DungeonClosingWall.h"
#include "Connectors/DungeonDoor.h"
#include "Components/DungeonExitPointComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonRoomSet.h"
#include "Generation/DungeonContentSet.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Components/SceneComponent.h"

namespace
{
	template <typename T>
	void ShuffleWithStream(TArray<T>& Array, const FRandomStream& Stream)
	{
		for (int32 i = Array.Num() - 1; i > 0; --i)
		{
			Array.Swap(i, Stream.RandRange(0, i));
		}
	}
}

ADungeonGenerator::ADungeonGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));

	// Required for HasAuthority() to mean anything on this actor: a non-replicated Actor has no
	// distinct client role, so its Role defaults to ROLE_Authority on every machine (server AND
	// every client) — without this, every client would independently run GenerateDungeon() too.
	bReplicates = true;
	// The generator must remain relevant even when clients are far from its origin.
	bAlwaysRelevant = true;
}

void ADungeonGenerator::GenerateWithLayout(const FDungeonLayoutStruct& InLayout, int32 InSeed)
{
	Layout = InLayout;
	Seed = InSeed;
	RegenerateDungeon();
}

void ADungeonGenerator::RegenerateDungeon()
{
	BaseSeed = (Seed == -1) ? FMath::Rand() : Seed;
	LastUsedSeed = BaseSeed;
	GenerationAttempt = 0;

	ClearGeneration();
	GenerateDungeon();
}

void ADungeonGenerator::ClearGeneration()
{
	if (!HasAuthority())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(GenerationStepTimerHandle);

	for (AActor* Actor : SpawnedActors)
	{
		if (IsValid(Actor))
		{
			DespawnContentActor(Actor);
		}
	}
	SpawnedActors.Reset();
	PlacedRooms.Reset();
	RoomCells.Reset();
	PlacementGrid.Reset();
	GridCellSize = 0.f;
	RoomDepths.Reset();
	ContentRecords.Reset();
	Connections.Reset();
	ConnectionExits.Reset();
	StartRoom.Reset();

	OpenExits.Reset();
	RoomsRemaining = 0;
	ContentSpawnTimeAccumulatedSeconds = 0.0;
	ContentActorsSpawnedCount = 0;
}

void ADungeonGenerator::GenerateDungeon()
{
	if (!HasAuthority())
	{
		UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: skipped — not authoritative (client)"));
		return;
	}

	if (!Layout.StartRoomClass || !Layout.RoomSet || Layout.RoomSet->Rooms.Num() == 0 || !Layout.ClosingWallClass)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: assign Layout StartRoomClass, RoomSet and ClosingWallClass before generating."));
		OnDungeonGenerated.Broadcast(false);
		return;
	}
	if (!ValidateGridLayout())
	{
		OnDungeonGenerated.Broadcast(false);
		return;
	}
	GridCellSize = Layout.StartRoomClass->GetDefaultObject<ADungeonRoomBase>()->RoomDimensions.Depth;
	const FTransform StartTransform = GetActorTransform();
	PlacementGrid.Initialize(StartTransform, GridCellSize);
	FIntPoint StartCell;
	if (!PlacementGrid.TryReserve(StartTransform, StartCell))
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: could not reserve Start cell"));
		OnDungeonGenerated.Broadcast(false);
		return;
	}

	// Attempt 0 uses the seed as-is; retries derive a new stream from it, so a seed always lands on the same retry.
	const int32 StreamSeed = GenerationAttempt == 0 ? BaseSeed : static_cast<int32>(HashCombine(GetTypeHash(BaseSeed), GetTypeHash(GenerationAttempt)));
	RandomStream.Initialize(StreamSeed);

	RoomsRemaining = Layout.RoomCount;

	UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: starting — RoomCount=%d Seed=%d Attempt=%d MaxPlacementAttemptsPerRoom=%d"),
		Layout.RoomCount, BaseSeed, GenerationAttempt, MaxPlacementAttemptsPerRoom);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonRoomBase* NewStartRoom = GetWorld()->SpawnActor<ADungeonRoomBase>(Layout.StartRoomClass, StartTransform, SpawnParams);
	if (!NewStartRoom)
	{
		PlacementGrid.Release(StartCell);
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: failed to spawn start room (%s)"), *GetNameSafe(Layout.StartRoomClass));
		OnDungeonGenerated.Broadcast(false);
		return;
	}
	FIntPoint ActualCell;
	if (!ValidateGridRoom(NewStartRoom, false, TEXT("spawned Start"))
		|| !PlacementGrid.TryGetCell(NewStartRoom->GetActorTransform(), ActualCell) || ActualCell != StartCell)
	{
		PlacementGrid.Release(StartCell);
		NewStartRoom->Destroy();
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: Start construction changed its grid footprint or transform"));
		OnDungeonGenerated.Broadcast(false);
		return;
	}
	RoomCells.Add(NewStartRoom, StartCell);
	StartRoom = NewStartRoom;
	AddPlacedRoom(NewStartRoom, nullptr);

	for (UDungeonExitPointComponent* Exit : NewStartRoom->GetExitPoints())
	{
		OpenExits.Add(Exit);
	}

	UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: start room spawned with %d exit(s)"), OpenExits.Num());

	GetWorldTimerManager().SetTimer(GenerationStepTimerHandle, this, &ADungeonGenerator::GenerateNextRoom,
		FMath::Max(GenerationStepInterval, KINDA_SMALL_NUMBER), true);
}

bool ADungeonGenerator::ValidateGridRoom(const ADungeonRoomBase* Room, bool bRequireBack, const FString& Context) const
{
	const ADungeonRoomBase* StartDefaults = Layout.StartRoomClass ? Layout.StartRoomClass->GetDefaultObject<ADungeonRoomBase>() : nullptr;
	if (!Room || !StartDefaults)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: missing room class (%s)"), *Context);
		return false;
	}
	const FDungeonRoomDimensionsStruct& Expected = StartDefaults->RoomDimensions;
	const FDungeonRoomDimensionsStruct& Dims = Room->RoomDimensions;
	if (!FMath::IsFinite(Dims.Depth) || !FMath::IsFinite(Dims.Width) || !FMath::IsFinite(Dims.Height)
		|| !FMath::IsNearlyEqual(Dims.Depth, Expected.Depth, 0.01f)
		|| !FMath::IsNearlyEqual(Dims.Width, Expected.Depth, 0.01f)
		|| !FMath::IsNearlyEqual(Dims.Height, Expected.Height, 0.01f))
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: %s (%s) is %.1fx%.1fx%.1f; expected %.1fx%.1fx%.1f"),
			*GetNameSafe(Room->GetClass()), *Context, Dims.Depth, Dims.Width, Dims.Height,
			Expected.Depth, Expected.Depth, Expected.Height);
		return false;
	}
	if (!Room->GetActorScale3D().Equals(FVector::OneVector)
		|| !Room->MeshAnchor || !Room->MeshAnchor->GetRelativeTransform().Equals(FTransform::Identity))
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: %s (%s) requires actor scale 1 and an identity MeshAnchor transform"),
			*GetNameSafe(Room->GetClass()), *Context);
		return false;
	}
	TSet<EDungeonRoomSideType> SeenSides;
	for (EDungeonRoomSideType Side : Room->ExitSides)
	{
		if (Side > EDungeonRoomSideType::Right || SeenSides.Contains(Side))
		{
			UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: invalid or duplicate ExitSides on %s (%s)"), *GetNameSafe(Room->GetClass()), *Context);
			return false;
		}
		SeenSides.Add(Side);
	}
	if (bRequireBack && !SeenSides.Contains(EDungeonRoomSideType::Back))
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: %s (%s) must have a Back entrance"), *GetNameSafe(Room->GetClass()), *Context);
		return false;
	}
	return true;
}

bool ADungeonGenerator::ValidateGridLayout() const
{
	const ADungeonRoomBase* StartDefaults = Layout.StartRoomClass->GetDefaultObject<ADungeonRoomBase>();
	const FDungeonRoomDimensionsStruct& Dims = StartDefaults->RoomDimensions;
	if (!FMath::IsFinite(Dims.Depth) || !FMath::IsFinite(Dims.Height) || Dims.Depth < 1.f || Dims.Height < 1.f
		|| !GetActorScale3D().Equals(FVector::OneVector)
		|| !GetActorQuat().GetUpVector().Equals(FVector::UpVector, 1.e-4))
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout requires positive finite dimensions, generator scale 1, and yaw-only rotation"));
		return false;
	}
	if (!ValidateGridRoom(StartDefaults, false, TEXT("StartRoomClass"))
		|| Layout.StartRoomClass->HasAnyClassFlags(CLASS_Abstract) || StartDefaults->ExitSides.IsEmpty())
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout requires a concrete StartRoomClass with at least one exit"));
		return false;
	}
	bool bHasSelectableRoom = false;
	for (const FDungeonRoomPoolEntryStruct& Entry : Layout.RoomSet->Rooms)
	{
		// PickRandomRoomClass clamps every weight to at least one, so validate every entry.
		if (!Entry.RoomClass || Entry.RoomClass->HasAnyClassFlags(CLASS_Abstract)
			|| !ValidateGridRoom(Entry.RoomClass->GetDefaultObject<ADungeonRoomBase>(), true, TEXT("RoomSet")))
		{
			UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: invalid selectable RoomSet entry %s"), *GetNameSafe(Entry.RoomClass));
			return false;
		}
		bHasSelectableRoom = true;
	}
	for (const TSubclassOf<ADungeonRoomBase>& RoomClass : Layout.FinalRooms)
	{
		if (!RoomClass || RoomClass->HasAnyClassFlags(CLASS_Abstract)
			|| !ValidateGridRoom(RoomClass->GetDefaultObject<ADungeonRoomBase>(), true, TEXT("FinalRooms")))
		{
			UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: invalid FinalRooms entry %s"), *GetNameSafe(RoomClass));
			return false;
		}
	}
	if (!bHasSelectableRoom)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid layout: RoomSet has no selectable room"));
	}
	return bHasSelectableRoom;
}

ADungeonRoomBase* ADungeonGenerator::SpawnRoomIfFree(TSubclassOf<ADungeonRoomBase> RoomClass, UDungeonExitPointComponent* Exit)
{
	if (!RoomClass || !IsValid(Exit)) { return nullptr; }
	const FIntPoint* ParentCell = RoomCells.Find(Cast<ADungeonRoomBase>(Exit->GetOwner()));
	const FTransform SpawnTransform(Exit->GetComponentRotation(), Exit->GetComponentLocation());
	FIntPoint Cell;
	if (!ParentCell || !PlacementGrid.TryGetCell(SpawnTransform, Cell)
		|| FMath::Abs(int64(Cell.X) - ParentCell->X) + FMath::Abs(int64(Cell.Y) - ParentCell->Y) != 1
		|| !PlacementGrid.TryReserve(SpawnTransform, Cell))
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonRoomBase* Room = GetWorld()->SpawnActor<ADungeonRoomBase>(RoomClass, SpawnTransform, SpawnParams);
	if (!Room)
	{
		PlacementGrid.Release(Cell);
		UE_LOG(LogDungeonGeneration, Warning, TEXT("SpawnRoomIfFree: SpawnActor(%s) failed"), *GetNameSafe(RoomClass));
		return nullptr;
	}

	FIntPoint ActualCell;
	if (!ValidateGridRoom(Room, true, TEXT("spawned room"))
		|| !PlacementGrid.TryGetCell(Room->GetActorTransform(), ActualCell) || ActualCell != Cell)
	{
		PlacementGrid.Release(Cell);
		Room->Destroy();
		UE_LOG(LogDungeonGeneration, Error, TEXT("Grid placement: %s construction changed its footprint or transform"), *GetNameSafe(RoomClass));
		return nullptr;
	}
	RoomCells.Add(Room, Cell);
	return Room;
}

void ADungeonGenerator::ReleaseRoomCell(ADungeonRoomBase* Room)
{
	if (const FIntPoint* Cell = RoomCells.Find(Room))
	{
		PlacementGrid.Release(*Cell);
		RoomCells.Remove(Room);
	}
}

void ADungeonGenerator::AddPlacedRoom(ADungeonRoomBase* Room, UDungeonExitPointComponent* AttachedAt)
{
	SpawnedActors.Add(Room);
	PlacedRooms.Add(Room);

	ADungeonRoomBase* FromRoom = AttachedAt ? Cast<ADungeonRoomBase>(AttachedAt->GetOwner()) : nullptr;
	RoomDepths.Add(Room, FromRoom ? RoomDepths.FindRef(FromRoom) + 1 : 0);

	if (AttachedAt)
	{
		FDungeonConnectionStruct Connection;
		Connection.FromRoom = FromRoom;
		Connection.ToRoom = Room;
		Connection.Opening = FTransform(AttachedAt->GetComponentRotation(), AttachedAt->GetComponentLocation());
		Connections.Add(Connection);
		ConnectionExits.Add(AttachedAt);
	}

	PopulateLocalContent(Room);
}

void ADungeonGenerator::GenerateNextRoom()
{
	if (RoomsRemaining <= 0 || OpenExits.Num() == 0)
	{
		UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateNextRoom: stopping — RoomsRemaining=%d OpenExits=%d"),
			RoomsRemaining, OpenExits.Num());
		GetWorldTimerManager().ClearTimer(GenerationStepTimerHandle);
		FinishGeneration();
		return;
	}

	const int32 SlotIndex = Layout.RoomCount - RoomsRemaining;
	bool bPlaced = false;

	for (int32 Attempt = 0; Attempt < MaxPlacementAttemptsPerRoom && !bPlaced; ++Attempt)
	{
		if (OpenExits.Num() == 0)
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: ran out of open exits mid-attempt"), SlotIndex);
			break;
		}

		const int32 ExitIndex = RandomStream.RandRange(0, OpenExits.Num() - 1);
		UDungeonExitPointComponent* ChosenExit = OpenExits[ExitIndex].Get();
		if (!ChosenExit)
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: dropped a stale exit reference"), SlotIndex);
			OpenExits.RemoveAtSwap(ExitIndex);
			continue;
		}

		const TSubclassOf<ADungeonRoomBase> RoomClass = Layout.RoomSet->PickRandomRoomClass(RandomStream);
		if (!RoomClass)
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: RoomSet returned no class, attempt %d/%d"),
				SlotIndex, Attempt + 1, MaxPlacementAttemptsPerRoom);
			continue;
		}

		ADungeonRoomBase* NewRoom = SpawnRoomIfFree(RoomClass, ChosenExit);
		if (!NewRoom)
		{
			UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateNextRoom[slot %d]: %s did not fit at attempt %d/%d, retrying"),
				SlotIndex, *GetNameSafe(RoomClass), Attempt + 1, MaxPlacementAttemptsPerRoom);
			continue;
		}

		// Clean placement: retire the exit we used and open up the new room's exits.
		OpenExits.RemoveAtSwap(ExitIndex);
		AddPlacedRoom(NewRoom, ChosenExit);

		for (UDungeonExitPointComponent* NewExit : NewRoom->GetExitPoints())
		{
			// NewRoom's Back exit is always the one it was just spawned through (ComputeSideTransform
			// puts Back at local (0,0,0), where the room was placed) — it's already connected, not a
			// genuinely open exit. Adding it here would get a ClosingWall spawned right at the connection.
			if (NewExit->Side == EDungeonRoomSideType::Back)
			{
				continue;
			}
			OpenExits.Add(NewExit);
		}

		UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateNextRoom[slot %d]: placed %s on attempt %d/%d (now %d open exit(s))"),
			SlotIndex, *GetNameSafe(RoomClass), Attempt + 1, MaxPlacementAttemptsPerRoom, OpenExits.Num());

		bPlaced = true;
	}

	if (!bPlaced)
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: gave up after %d attempt(s), skipping this slot"),
			SlotIndex, MaxPlacementAttemptsPerRoom);
	}

	// Whether this slot succeeded or exhausted its retries, move on so a cramped layout can't hang generation.
	--RoomsRemaining;
}

bool ADungeonGenerator::PlaceFinalRooms()
{
	if (Layout.FinalRooms.Num() == 0)
	{
		return true;
	}

	// Deepest open exits first, so the end of the dungeon is as far from the start as the layout allows.
	// Shuffled before the stable sort so equally deep exits are tried in a seed-random order.
	TArray<UDungeonExitPointComponent*> Candidates;
	for (const TWeakObjectPtr<UDungeonExitPointComponent>& Exit : OpenExits)
	{
		if (UDungeonExitPointComponent* ValidExit = Exit.Get())
		{
			Candidates.Add(ValidExit);
		}
	}
	ShuffleWithStream(Candidates, RandomStream);
	auto DepthOf = [this](const UDungeonExitPointComponent* Exit)
	{
		return RoomDepths.FindRef(Cast<ADungeonRoomBase>(Exit->GetOwner()));
	};
	Candidates.StableSort([&DepthOf](const UDungeonExitPointComponent& A, const UDungeonExitPointComponent& B)
	{
		return DepthOf(&A) > DepthOf(&B);
	});

	const int32 NumTries = FMath::Min(Candidates.Num(), MaxPlacementAttemptsPerRoom);
	for (int32 Try = 0; Try < NumTries; ++Try)
	{
		// Chain[i] is attached at ChainExits[i]; the first at an open exit, each next one at an exit of the previous.
		TArray<ADungeonRoomBase*> Chain;
		TArray<UDungeonExitPointComponent*> ChainExits;
		TArray<UDungeonExitPointComponent*> ExitsToTry = { Candidates[Try] };

		for (const TSubclassOf<ADungeonRoomBase>& RoomClass : Layout.FinalRooms)
		{
			ADungeonRoomBase* Room = nullptr;
			for (UDungeonExitPointComponent* Exit : ExitsToTry)
			{
				Room = SpawnRoomIfFree(RoomClass, Exit);
				if (Room)
				{
					ChainExits.Add(Exit);
					break;
				}
			}
			if (!Room)
			{
				break;
			}
			Chain.Add(Room);

			ExitsToTry.Reset();
			for (UDungeonExitPointComponent* Exit : Room->GetExitPoints())
			{
				if (Exit->Side != EDungeonRoomSideType::Back)
				{
					ExitsToTry.Add(Exit);
				}
			}
			ShuffleWithStream(ExitsToTry, RandomStream);
		}

		if (Chain.Num() < Layout.FinalRooms.Num())
		{
			for (ADungeonRoomBase* Room : Chain)
			{
				ReleaseRoomCell(Room);
				Room->Destroy();
			}
			continue;
		}

		OpenExits.Remove(ChainExits[0]);
		for (int32 i = 0; i < Chain.Num(); ++i)
		{
			AddPlacedRoom(Chain[i], ChainExits[i]);
		}
		// Chain exits nothing was attached to get closing walls like any other open exit.
		for (ADungeonRoomBase* Room : Chain)
		{
			for (UDungeonExitPointComponent* Exit : Room->GetExitPoints())
			{
				if (Exit->Side != EDungeonRoomSideType::Back && !ChainExits.Contains(Exit))
				{
					OpenExits.Add(Exit);
				}
			}
		}

		UE_LOG(LogDungeonGeneration, Log, TEXT("PlaceFinalRooms: placed %d final room(s) at depth %d (try %d/%d)"),
			Chain.Num(), DepthOf(ChainExits[0]) + 1, Try + 1, NumTries);
		return true;
	}

	return false;
}

void ADungeonGenerator::FinishGeneration()
{
	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: %d open exit(s), %d connection(s)"),
		OpenExits.Num(), Connections.Num());

	bool bSuccess = true;
	if (!PlaceFinalRooms())
	{
		if (GenerationAttempt + 1 < MaxGenerationAttempts)
		{
			++GenerationAttempt;
			UE_LOG(LogDungeonGeneration, Warning, TEXT("FinishGeneration: final rooms did not fit — regenerating (attempt %d/%d)"),
				GenerationAttempt + 1, MaxGenerationAttempts);
			ClearGeneration();
			GenerateDungeon();
			return;
		}

		UE_LOG(LogDungeonGeneration, Error, TEXT("FinishGeneration: final rooms did not fit after %d attempt(s) — the dungeon has no end"),
			MaxGenerationAttempts);
		bSuccess = false;
	}

	int32 ClosingWallsSpawned = 0;
	for (const TWeakObjectPtr<UDungeonExitPointComponent>& Exit : OpenExits)
	{
		if (UDungeonExitPointComponent* ValidExit = Exit.Get())
		{
			if (AActor* Wall = GetWorld()->SpawnActor<ADungeonClosingWall>(Layout.ClosingWallClass, ComputeConnectorTransform(ValidExit)))
			{
				SpawnedActors.Add(Wall);
				++ClosingWallsSpawned;
			}
		}
	}

	int32 ConnectorsSpawned = 0;
	int32 BackDoorsSpawned = 0;
	if (Layout.ConnectorClass)
	{
		const bool bSpawnBackDoors = Layout.ConnectorClass->IsChildOf(ADungeonDoor::StaticClass());
		for (int32 i = 0; i < ConnectionExits.Num(); ++i)
		{
			const UDungeonExitPointComponent* Exit = ConnectionExits[i].Get();
			if (!Exit)
			{
				continue;
			}
			if (AActor* Connector = GetWorld()->SpawnActor<AActor>(Layout.ConnectorClass, ComputeConnectorTransform(Exit)))
			{
				SpawnedActors.Add(Connector);
				Connections[i].Connector = Connector;
				++ConnectorsSpawned;

				if (bSpawnBackDoors && IsValid(Connections[i].ToRoom))
				{
				for (UDungeonExitPointComponent* BackExit : Connections[i].ToRoom->GetExitPoints())
				{
					if (BackExit->Side != EDungeonRoomSideType::Back)
					{
						continue;
					}

					FActorSpawnParameters SpawnParams;
					SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (AActor* BackDoor = GetWorld()->SpawnActor<AActor>(Layout.ConnectorClass,
						ComputeConnectorTransform(BackExit), SpawnParams))
					{
						SpawnedActors.Add(BackDoor);
						Connections[i].BackConnector = BackDoor;
						++BackDoorsSpawned;
					}
					break;
				}
				}
			}
		}
	}

	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: done — Rooms=%d ClosingWalls=%d Connectors=%d BackDoors=%d"),
		PlacedRooms.Num(), ClosingWallsSpawned, ConnectorsSpawned, BackDoorsSpawned);

	// Global-selection content needs the full room list, so it only runs now, not as each room is placed.
	PopulateGlobalContent(EDungeonContentCategoryType::Puzzle, Layout.PuzzleSet, Layout.PuzzleCount);
	PopulateGlobalContent(EDungeonContentCategoryType::SecretMerchant, Layout.SecretMerchantSet, Layout.SecretMerchantCount);

	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: content spawn baseline — %d actor(s) in %.2fms (all spawned up front; compare against lazy/on-room-entry spawning later)"),
		ContentActorsSpawnedCount, ContentSpawnTimeAccumulatedSeconds * 1000.0);

	RebuildNavigation();

	OnDungeonGenerated.Broadcast(bSuccess);
}

TArray<ADungeonRoomBase*> ADungeonGenerator::GetRooms() const
{
	TArray<ADungeonRoomBase*> Rooms;
	for (ADungeonRoomBase* Room : PlacedRooms)
	{
		if (IsValid(Room))
		{
			Rooms.Add(Room);
		}
	}
	return Rooms;
}

TArray<AActor*> ADungeonGenerator::GetRoomContent(const ADungeonRoomBase* Room, EDungeonContentCategoryType Category) const
{
	TArray<AActor*> Content;
	for (const FDungeonContentRecordStruct& Record : ContentRecords)
	{
		if (Record.Room == Room && Record.Category == Category && IsValid(Record.Actor))
		{
			Content.Add(Record.Actor);
		}
	}
	return Content;
}

FTransform ADungeonGenerator::ComputeConnectorTransform(const UDungeonExitPointComponent* ExitPoint) const
{
	const FRotator Rotation = ExitPoint->GetComponentRotation();
	const FVector Location = ExitPoint->GetComponentLocation() + Rotation.RotateVector(ConnectorOffset);
	return FTransform(Rotation + FRotator(0.f, 90.f, 0.f), Location);
}

void ADungeonGenerator::RebuildNavigation()
{
	if (UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		UE_LOG(LogDungeonGeneration, Log, TEXT("RebuildNavigation: rebuilding nav mesh"));
		NavSystem->Build();
	}
	else
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("RebuildNavigation: no UNavigationSystemV1 found (no NavMeshBoundsVolume in the level?)"));
	}
}

AActor* ADungeonGenerator::SpawnContentActor_Implementation(TSubclassOf<AActor> ContentClass, const FTransform& Transform)
{
	return GetWorld()->SpawnActor<AActor>(ContentClass, Transform);
}

void ADungeonGenerator::DespawnContentActor_Implementation(AActor* ContentActor)
{
	if (IsValid(ContentActor))
	{
		ContentActor->Destroy();
	}
}

bool ADungeonGenerator::FindSpawnPointInZone(const UDungeonContentZoneComponent* Zone, FVector& OutPoint) const
{
	return Zone->FindSpawnPoint(RandomStream, ContentClearanceRadius, MaxContentPlacementAttempts,
		ContentFloorSearchDepth, OutPoint);
}

bool ADungeonGenerator::SpawnContentInZone(const UDungeonContentZoneComponent* Zone, EDungeonContentCategoryType Category, TSubclassOf<AActor> ContentClass)
{
	FTransform SpawnTransform;
	if (Category == EDungeonContentCategoryType::Trap
		&& Zone->TrapPlacementSurface == EDungeonTrapPlacementSurface::Wall)
	{
		if (!Zone->FindWallSpawnTransform(RandomStream, ContentClearanceRadius,
			MaxContentPlacementAttempts, SpawnTransform))
		{
			return false;
		}
	}
	else
	{
		FVector SpawnPoint;
		if (!FindSpawnPointInZone(Zone, SpawnPoint))
		{
			return false;
		}
		const FRotator SpawnRotation = Category == EDungeonContentCategoryType::Trap
			? FRotator(0.f, Zone->GetComponentRotation().Yaw, 0.f)
			: FRotator::ZeroRotator;
		SpawnTransform = FTransform(SpawnRotation, SpawnPoint);
	}

	const double StartTime = FPlatformTime::Seconds();
	AActor* Content = SpawnContentActor(ContentClass, SpawnTransform);
	ContentSpawnTimeAccumulatedSeconds += FPlatformTime::Seconds() - StartTime;

	if (!Content)
	{
		return false;
	}

	SpawnedActors.Add(Content);
	++ContentActorsSpawnedCount;

	FDungeonContentRecordStruct Record;
	Record.Actor = Content;
	Record.Room = Cast<ADungeonRoomBase>(Zone->GetOwner());
	Record.Category = Category;
	ContentRecords.Add(Record);
	return true;
}

void ADungeonGenerator::PopulateLocalContent(ADungeonRoomBase* Room)
{
	if (Room->bSpawnMonstersDuringGeneration)
	{
		PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Monster, Layout.MonsterSet);
	}
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Treasure, Layout.TreasureSet);
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Trap, Layout.TrapSet);
}

void ADungeonGenerator::PopulateRoomContentForCategory(ADungeonRoomBase* Room, EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet)
{
	if (Category != EDungeonContentCategoryType::Trap && (!ContentSet || ContentSet->Entries.Num() == 0))
	{
		if (Category == EDungeonContentCategoryType::Monster && Room->GetContentZones(Category).ContainsByPredicate([](const UDungeonContentZoneComponent* Zone)
		{
			return Zone->MaxSpawnCount > 0;
		}))
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("Monster zones on %s cannot spawn: MonsterSet is missing or empty"), *GetNameSafe(Room));
		}
		return;
	}

	for (UDungeonContentZoneComponent* Zone : Room->GetContentZones(Category))
	{
		UDungeonContentSet* ZoneContentSet = ContentSet;
		if (Category == EDungeonContentCategoryType::Trap)
		{
			ZoneContentSet = Zone->TrapSetOverride;
			if (!ZoneContentSet)
			{
				ZoneContentSet = Zone->TrapPlacementSurface == EDungeonTrapPlacementSurface::Wall
					? Layout.WallTrapSet.Get()
					: (Layout.FloorTrapSet ? Layout.FloorTrapSet.Get() : Layout.TrapSet.Get());
			}
			if (!ZoneContentSet || ZoneContentSet->Entries.IsEmpty())
			{
				UE_LOG(LogDungeonGeneration, Warning, TEXT("Trap zone %s on %s has no %s trap set"),
					*Zone->GetName(), *GetNameSafe(Room),
					Zone->TrapPlacementSurface == EDungeonTrapPlacementSurface::Wall ? TEXT("wall") : TEXT("floor"));
				continue;
			}
		}

		if (Category == EDungeonContentCategoryType::Monster)
		{
			const int32 MinCount = FMath::Max(0, Zone->MinSpawnCount);
			const int32 MaxCount = FMath::Max(MinCount, Zone->MaxSpawnCount);
			const int32 TargetCount = RandomStream.RandRange(MinCount, MaxCount);
			int32 SpawnedCount = 0;
			// Give a failed placement another chance at a different point before accepting a shortfall.
			const int32 MaxSpawnAttempts = TargetCount + FMath::Max(1, MaxContentPlacementAttempts);
			for (int32 Attempt = 0; Attempt < MaxSpawnAttempts && SpawnedCount < TargetCount; ++Attempt)
			{
				const TSubclassOf<AActor> ContentClass = ContentSet->PickRandomContentClass(RandomStream);
				if (ContentClass && SpawnContentInZone(Zone, Category, ContentClass))
				{
					++SpawnedCount;
				}
			}
			if (SpawnedCount < TargetCount)
			{
				UE_LOG(LogDungeonGeneration, Warning, TEXT("Monster zone %s on %s spawned %d/%d target monsters (minimum %d); check its floor, free space, and MonsterSet"),
					*Zone->GetName(), *GetNameSafe(Room), SpawnedCount, TargetCount, MinCount);
			}
			continue;
		}

		if (RandomStream.FRand() > Layout.LocalContentSpawnChance)
		{
			continue;
		}

		const TSubclassOf<AActor> ContentClass = ZoneContentSet->PickRandomContentClass(RandomStream);
		if (ContentClass)
		{
			SpawnContentInZone(Zone, Category, ContentClass);
		}
	}
}

int32 ADungeonGenerator::PopulateGlobalContent(EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet, int32 Count)
{
	if (!ContentSet || ContentSet->Entries.Num() == 0 || Count <= 0)
	{
		return 0;
	}

	TArray<UDungeonContentZoneComponent*> CandidateZones;
	for (ADungeonRoomBase* Room : PlacedRooms)
	{
		if (IsValid(Room))
		{
			CandidateZones.Append(Room->GetContentZones(Category));
		}
	}

	// Shuffle so the N picks are distinct without re-testing already-picked candidates — unlike the
	// per-slot retry loops above, a global pick genuinely needs unique zones, not just "good enough".
	ShuffleWithStream(CandidateZones, RandomStream);

	const int32 SpawnTarget = FMath::Min(Count, CandidateZones.Num());
	int32 SpawnedCount = 0;
	for (int32 i = 0; i < SpawnTarget; ++i)
	{
		const TSubclassOf<AActor> ContentClass = ContentSet->PickRandomContentClass(RandomStream);
		if (ContentClass && SpawnContentInZone(CandidateZones[i], Category, ContentClass))
		{
			++SpawnedCount;
		}
	}

	if (SpawnedCount < Count)
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("PopulateGlobalContent: placed %d/%d (only %d eligible zone(s) found)"),
			SpawnedCount, Count, CandidateZones.Num());
	}

	return SpawnedCount;
}
