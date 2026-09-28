#include "Generation/DungeonGenerator.h"
#include "PCGDungeon.h"
#include "Rooms/DungeonRoomBase.h"
#include "Rooms/DungeonBossRoom.h"
#include "Connectors/DungeonDoor.h"
#include "Connectors/DungeonClosingWall.h"
#include "Components/DungeonExitPointComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonRoomSet.h"
#include "Generation/DungeonContentSet.h"
#include "NavigationSystem.h"

ADungeonGenerator::ADungeonGenerator()
{
	PrimaryActorTick.bCanEverTick = false;

	// Required for HasAuthority() to mean anything on this actor: a non-replicated Actor has no
	// distinct client role, so its Role defaults to ROLE_Authority on every machine (server AND
	// every client) — without this, every client would independently run GenerateDungeon() too.
	bReplicates = true;
}

void ADungeonGenerator::BeginPlay()
{
	Super::BeginPlay();
	RegenerateDungeon();
}

void ADungeonGenerator::RegenerateDungeon()
{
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

	OpenExits.Reset();
	ConfirmedConnections.Reset();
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

	// DoorClass is intentionally not required: leaving it unassigned just means FinishGeneration's
	// door-spawn loop spawns nothing (doors aren't in use yet).
	if (!StartRoomClass || !RoomSet || RoomSet->Rooms.Num() == 0 || !BossRoomClass || !ClosingWallClass)
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateDungeon: assign StartRoomClass, RoomSet, BossRoomClass and ClosingWallClass before generating."));
		return;
	}

	const int32 ResolvedSeed = (Seed == -1) ? FMath::Rand() : Seed;
	RandomStream.Initialize(ResolvedSeed);
	LastUsedSeed = ResolvedSeed;

	RoomsRemaining = RoomCount;

	UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: starting — RoomCount=%d Seed=%d MaxPlacementAttemptsPerRoom=%d"),
		RoomCount, ResolvedSeed, MaxPlacementAttemptsPerRoom);

	ADungeonRoomBase* StartRoom = GetWorld()->SpawnActor<ADungeonRoomBase>(StartRoomClass, GetActorTransform());
	if (!StartRoom)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("GenerateDungeon: failed to spawn start room (%s)"), *GetNameSafe(StartRoomClass));
		return;
	}
	SpawnedActors.Add(StartRoom);
	PopulateLocalContent(StartRoom);

	for (UDungeonExitPointComponent* Exit : StartRoom->GetExitPoints())
	{
		OpenExits.Add(Exit);
	}

	UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: start room spawned with %d exit(s)"), OpenExits.Num());

	GetWorldTimerManager().SetTimer(GenerationStepTimerHandle, this, &ADungeonGenerator::GenerateNextRoom,
		FMath::Max(GenerationStepInterval, KINDA_SMALL_NUMBER), true);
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

	const int32 SlotIndex = RoomCount - RoomsRemaining;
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

		const TSubclassOf<ADungeonRoomBase> RoomClass = RoomSet->PickRandomRoomClass(RandomStream);
		if (!RoomClass)
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: RoomSet returned no class, attempt %d/%d"),
				SlotIndex, Attempt + 1, MaxPlacementAttemptsPerRoom);
			continue;
		}

		const FTransform SpawnTransform(ChosenExit->GetComponentRotation(), ChosenExit->GetComponentLocation());

		ADungeonRoomBase* NewRoom = GetWorld()->SpawnActor<ADungeonRoomBase>(RoomClass, SpawnTransform);
		if (!NewRoom)
		{
			UE_LOG(LogDungeonGeneration, Warning, TEXT("GenerateNextRoom[slot %d]: SpawnActor(%s) failed, attempt %d/%d"),
				SlotIndex, *GetNameSafe(RoomClass), Attempt + 1, MaxPlacementAttemptsPerRoom);
			continue;
		}

		const int32 OverlapCount = NewRoom->GetOverlappingRooms().Num();
		if (OverlapCount > 0)
		{
			UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateNextRoom[slot %d]: %s overlapped %d room(s) at attempt %d/%d, destroying and retrying"),
				SlotIndex, *GetNameSafe(RoomClass), OverlapCount, Attempt + 1, MaxPlacementAttemptsPerRoom);
			NewRoom->Destroy();
			continue;
		}

		// Clean placement: retire the exit we used, remember it for a door, and open up the new room's exits.
		SpawnedActors.Add(NewRoom);
		PopulateLocalContent(NewRoom);
		OpenExits.RemoveAtSwap(ExitIndex);
		ConfirmedConnections.Add(ChosenExit);

		for (UDungeonExitPointComponent* NewExit : NewRoom->GetExitPoints())
		{
			// NewRoom's Back exit is always the one it was just spawned through (ComputeSideTransform
			// puts Back at local (0,0,0), where SpawnTransform placed the room) — it's already
			// connected, not a genuinely open exit. Adding it here would get a ClosingWall spawned
			// right at the connection, blocking the passage.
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

void ADungeonGenerator::FinishGeneration()
{
	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: %d open exit(s), %d confirmed connection(s)"),
		OpenExits.Num(), ConfirmedConnections.Num());

	bool bBossRoomSpawned = false;
	for (int32 Attempt = 0; Attempt < MaxPlacementAttemptsPerRoom && !bBossRoomSpawned; ++Attempt)
	{
		if (OpenExits.Num() == 0)
		{
			break;
		}

		const int32 BossExitIndex = RandomStream.RandRange(0, OpenExits.Num() - 1);
		UDungeonExitPointComponent* BossExit = OpenExits[BossExitIndex].Get();
		if (!BossExit)
		{
			OpenExits.RemoveAtSwap(BossExitIndex);
			continue;
		}

		const FTransform SpawnTransform(BossExit->GetComponentRotation(), BossExit->GetComponentLocation());
		ADungeonBossRoom* BossRoom = GetWorld()->SpawnActor<ADungeonBossRoom>(BossRoomClass, SpawnTransform);
		if (!BossRoom)
		{
			UE_LOG(LogDungeonGeneration, Error, TEXT("FinishGeneration: SpawnActor(%s) failed for boss room, attempt %d/%d"),
				*GetNameSafe(BossRoomClass), Attempt + 1, MaxPlacementAttemptsPerRoom);
			continue;
		}

		if (BossRoom->GetOverlappingRooms().Num() > 0)
		{
			UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: boss room overlapped, destroying and retrying, attempt %d/%d"),
				Attempt + 1, MaxPlacementAttemptsPerRoom);
			BossRoom->Destroy();
			continue;
		}

		SpawnedActors.Add(BossRoom);
		OpenExits.RemoveAtSwap(BossExitIndex);
		ConfirmedConnections.Add(BossExit);
		bBossRoomSpawned = true;
	}

	if (!bBossRoomSpawned)
	{
		UE_LOG(LogDungeonGeneration, Warning, TEXT("FinishGeneration: could not place boss room without overlap after %d attempt(s)"), MaxPlacementAttemptsPerRoom);
	}

	int32 ClosingWallsSpawned = 0;
	for (const TWeakObjectPtr<UDungeonExitPointComponent>& Exit : OpenExits)
	{
		if (UDungeonExitPointComponent* ValidExit = Exit.Get())
		{
			if (AActor* Wall = GetWorld()->SpawnActor<ADungeonClosingWall>(ClosingWallClass, ComputeConnectorTransform(ValidExit)))
			{
				SpawnedActors.Add(Wall);
				++ClosingWallsSpawned;
			}
		}
	}

	int32 DoorsSpawned = 0;
	// DoorClass is optional (doors aren't in use yet) — skip the loop entirely rather than spawning
	// with a null class per connection, which would waste the transform work and log an engine
	// error for every single one.
	if (DoorClass)
	{
		for (const TWeakObjectPtr<UDungeonExitPointComponent>& Exit : ConfirmedConnections)
		{
			if (UDungeonExitPointComponent* ValidExit = Exit.Get())
			{
				if (AActor* Door = GetWorld()->SpawnActor<ADungeonDoor>(DoorClass, ComputeConnectorTransform(ValidExit)))
				{
					SpawnedActors.Add(Door);
					++DoorsSpawned;
				}
			}
		}
	}

	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: done — ClosingWalls=%d Doors=%d"), ClosingWallsSpawned, DoorsSpawned);

	// Global-selection content needs the full room list, so it only runs now, not as each room is placed.
	PopulateGlobalContent(EDungeonContentCategoryType::Puzzle, PuzzleSet, PuzzleCount);
	PopulateGlobalContent(EDungeonContentCategoryType::SecretMerchant, SecretMerchantSet, SecretMerchantCount);

	UE_LOG(LogDungeonGeneration, Log, TEXT("FinishGeneration: content spawn baseline — %d actor(s) in %.2fms (all spawned up front; compare against lazy/on-room-entry spawning later)"),
		ContentActorsSpawnedCount, ContentSpawnTimeAccumulatedSeconds * 1000.0);

	RebuildNavigation();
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

void ADungeonGenerator::PopulateLocalContent(ADungeonRoomBase* Room)
{
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Monster, MonsterSet);
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Treasure, TreasureSet);
	PopulateRoomContentForCategory(Room, EDungeonContentCategoryType::Trap, TrapSet);
}

void ADungeonGenerator::PopulateRoomContentForCategory(ADungeonRoomBase* Room, EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet)
{
	if (!ContentSet || ContentSet->Entries.Num() == 0)
	{
		return;
	}

	for (UDungeonContentZoneComponent* Zone : Room->GetContentZones(Category))
	{
		if (RandomStream.FRand() > LocalContentSpawnChance)
		{
			continue;
		}

		const TSubclassOf<AActor> ContentClass = ContentSet->PickRandomContentClass(RandomStream);
		if (!ContentClass)
		{
			continue;
		}

		FVector SpawnPoint;
		if (!FindSpawnPointInZone(Zone, SpawnPoint))
		{
			continue;
		}

		const double StartTime = FPlatformTime::Seconds();
		AActor* Content = SpawnContentActor(ContentClass, FTransform(SpawnPoint));
		ContentSpawnTimeAccumulatedSeconds += FPlatformTime::Seconds() - StartTime;

		if (Content)
		{
			SpawnedActors.Add(Content);
			++ContentActorsSpawnedCount;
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
	for (AActor* Actor : SpawnedActors)
	{
		if (ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(Actor))
		{
			CandidateZones.Append(Room->GetContentZones(Category));
		}
	}

	// Fisher-Yates shuffle so the N picks are distinct without re-testing already-picked candidates —
	// unlike the per-slot retry loops above, a global pick genuinely needs unique zones, not just "good enough".
	for (int32 i = CandidateZones.Num() - 1; i > 0; --i)
	{
		const int32 j = RandomStream.RandRange(0, i);
		CandidateZones.Swap(i, j);
	}

	const int32 SpawnTarget = FMath::Min(Count, CandidateZones.Num());
	int32 SpawnedCount = 0;
	for (int32 i = 0; i < SpawnTarget; ++i)
	{
		const TSubclassOf<AActor> ContentClass = ContentSet->PickRandomContentClass(RandomStream);
		if (!ContentClass)
		{
			continue;
		}

		FVector SpawnPoint;
		if (!FindSpawnPointInZone(CandidateZones[i], SpawnPoint))
		{
			continue;
		}

		const double StartTime = FPlatformTime::Seconds();
		AActor* Content = SpawnContentActor(ContentClass, FTransform(SpawnPoint));
		ContentSpawnTimeAccumulatedSeconds += FPlatformTime::Seconds() - StartTime;

		if (Content)
		{
			SpawnedActors.Add(Content);
			++ContentActorsSpawnedCount;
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
