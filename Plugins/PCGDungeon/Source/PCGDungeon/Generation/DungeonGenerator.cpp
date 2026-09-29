#include "Generation/DungeonGenerator.h"
#include "PCGDungeon.h"
#include "Rooms/DungeonRoomBase.h"
#include "Connectors/DungeonClosingWall.h"
#include "Components/DungeonExitPointComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonRoomSet.h"
#include "Generation/DungeonContentSet.h"
#include "NavigationSystem.h"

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

	// Required for HasAuthority() to mean anything on this actor: a non-replicated Actor has no
	// distinct client role, so its Role defaults to ROLE_Authority on every machine (server AND
	// every client) — without this, every client would independently run GenerateDungeon() too.
	bReplicates = true;
	// No components/transform to judge relevancy by — without this the net driver warns every tick.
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

	// Attempt 0 uses the seed as-is; retries derive a new stream from it, so a seed always lands on the same retry.
	const int32 StreamSeed = GenerationAttempt == 0 ? BaseSeed : static_cast<int32>(HashCombine(GetTypeHash(BaseSeed), GetTypeHash(GenerationAttempt)));
	RandomStream.Initialize(StreamSeed);

	RoomsRemaining = Layout.RoomCount;

	UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: starting — RoomCount=%d Seed=%d Attempt=%d MaxPlacementAttemptsPerRoom=%d"),
		Layout.RoomCount, BaseSeed, GenerationAttempt, MaxPlacementAttemptsPerRoom);

	ADungeonRoomBase* NewStartRoom = GetWorld()->SpawnActor<ADungeonRoomBase>(Layout.StartRoomClass, GetActorTransform());
	if (!NewStartRoom)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: failed to spawn start room (%s)"), *GetNameSafe(Layout.StartRoomClass));
		OnDungeonGenerated.Broadcast(false);
		return;
	}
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

ADungeonRoomBase* ADungeonGenerator::SpawnRoomIfFree(TSubclassOf<ADungeonRoomBase> RoomClass, UDungeonExitPointComponent* Exit)
{
	const FTransform SpawnTransform(Exit->GetComponentRotation(), Exit->GetComponentLocation());
	ADungeonRoomBase* Room = GetWorld()->SpawnActor<ADungeonRoomBase>(RoomClass, SpawnTransform);
	if (!Room)
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("SpawnRoomIfFree: SpawnActor(%s) failed"), *GetNameSafe(RoomClass));
		return nullptr;
	}

	if (Room->GetOverlappingRooms().Num() > 0)
	{
		Room->Destroy();
		return nullptr;
	}
	return Room;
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
	if (Layout.ConnectorClass)
	{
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
			}
		}
	}

	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: done — Rooms=%d ClosingWalls=%d Connectors=%d"),
		PlacedRooms.Num(), ClosingWallsSpawned, ConnectorsSpawned);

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
	const FVector Extent = Zone->GetScaledBoxExtent();
	const FTransform& ZoneTransform = Zone->GetComponentTransform();

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DungeonContentSpawn), false);
	const FCollisionShape Clearance = FCollisionShape::MakeSphere(ContentClearanceRadius);

	// A room's floor is its local Z=0 (see the room authoring guide). A hit well above that is the top
	// of a prop/pillar, not floor.
	constexpr float MaxFloorHeightOffset = 30.f;
	const float RoomFloorZ = Zone->GetOwner()->GetActorLocation().Z;

	// Only X/Y are random: the point is dropped onto whatever floor is below it, so a tall zone can't
	// float content in mid-air or bury it. Anything that blocks pawns at that spot (walls, props,
	// already-spawned content) rejects the point and another is tried.
	for (int32 Attempt = 0; Attempt < MaxContentPlacementAttempts; ++Attempt)
	{
		const FVector Local(RandomStream.FRandRange(-Extent.X, Extent.X), RandomStream.FRandRange(-Extent.Y, Extent.Y), 0.f);
		const FVector Top = ZoneTransform.TransformPosition(Local + FVector(0.f, 0.f, Extent.Z));
		const FVector Bottom = ZoneTransform.TransformPosition(Local - FVector(0.f, 0.f, Extent.Z + ContentFloorSearchDepth));

		FHitResult FloorHit;
		if (!GetWorld()->LineTraceSingleByChannel(FloorHit, Top, Bottom, ECC_Visibility, QueryParams)
			|| FMath::Abs(FloorHit.ImpactPoint.Z - RoomFloorZ) > MaxFloorHeightOffset)
		{
			continue;
		}

		const FVector ClearanceCenter = FloorHit.ImpactPoint + FVector(0.f, 0.f, ContentClearanceRadius + 2.f);
		if (GetWorld()->OverlapBlockingTestByChannel(ClearanceCenter, FQuat::Identity, ECC_Pawn, Clearance, QueryParams))
		{
			continue;
		}

		OutPoint = FloorHit.ImpactPoint;
		return true;
	}

	UE_LOG(LogDungeonGeneration, Warning, TEXT("No clear floor found in content zone %s on %s after %d attempts — skipped"),
		*Zone->GetName(), *GetNameSafe(Zone->GetOwner()), MaxContentPlacementAttempts);
	return false;
}

bool ADungeonGenerator::SpawnContentInZone(const UDungeonContentZoneComponent* Zone, EDungeonContentCategoryType Category, TSubclassOf<AActor> ContentClass)
{
	FVector SpawnPoint;
	if (!FindSpawnPointInZone(Zone, SpawnPoint))
	{
		return false;
	}

	const double StartTime = FPlatformTime::Seconds();
	AActor* Content = SpawnContentActor(ContentClass, FTransform(SpawnPoint));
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
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Monster, Layout.MonsterSet);
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Treasure, Layout.TreasureSet);
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Trap, Layout.TrapSet);
}

void ADungeonGenerator::PopulateRoomContentForCategory(ADungeonRoomBase* Room, EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet)
{
	if (!ContentSet || ContentSet->Entries.Num() == 0)
	{
		return;
	}

	for (UDungeonContentZoneComponent* Zone : Room->GetContentZones(Category))
	{
		if (RandomStream.FRand() > Layout.LocalContentSpawnChance)
		{
			continue;
		}

		const TSubclassOf<AActor> ContentClass = ContentSet->PickRandomContentClass(RandomStream);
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
