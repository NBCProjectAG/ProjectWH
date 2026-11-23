#include "Generation/DungeonGenerator.h"
#include "PCGDungeon.h"
#include "Rooms/DungeonRoomBase.h"
#include "Rooms/DungeonRoomPlacementListener.h"
#include "Rooms/DungeonRoomTypeProvider.h"
#include "Connectors/DungeonPortal.h"
#include "Components/DungeonPortalPointComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonRoomSet.h"
#include "Generation/DungeonContentSet.h"
#include "NavigationSystem.h"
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

	int32 ChoosePortalLayerWidth(const FDungeonLayoutStruct& Layout, int32 Depth, int32 PreviousWidth,
		bool bForced, const FRandomStream& Stream)
	{
		if (Depth == 0 || bForced || Layout.MaxPortalsPerRoom == 1) return 1;

		const int32 MaxWidth = FMath::Min(Layout.MaxNodesPerDepth, PreviousWidth * Layout.MaxPortalsPerRoom);
		const int32 Width = FMath::Min(PreviousWidth, MaxWidth);
		if (Depth == 1 && Layout.bForceFirstBranch) return FMath::Min(2, MaxWidth);
		if (Depth > 1 && PreviousWidth == 1) return FMath::Min(2, MaxWidth);

		const float GrowChance = PreviousWidth == 4 ? 0.f : Layout.BranchChance;
		const float ShrinkChance = PreviousWidth == 4 ? Layout.FourNodeConvergeChance : Layout.ConvergeChance;
		const float Roll = Stream.FRand();
		if (Roll < GrowChance && Width < MaxWidth) return Width + 1;
		if (Roll >= GrowChance && Roll < GrowChance + ShrinkChance && Width > 1) return Width - 1;
		return Width;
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

	ClearGeneration();
	GenerateDungeon();
}

void ADungeonGenerator::ClearGeneration()
{
	if (!HasAuthority())
	{
		return;
	}


	for (AActor* Actor : SpawnedActors)
	{
		if (IsValid(Actor))
		{
			DespawnContentActor(Actor);
		}
	}
	SpawnedActors.Reset();
	PlacedRooms.Reset();
	ContentRecords.Reset();
	Connections.Reset();
	StartRoom.Reset();

	ContentSpawnTimeAccumulatedSeconds = 0.0;
	ContentActorsSpawnedCount = 0;
}

bool ADungeonGenerator::ReplacePortalClassForTargetNode(int32 TargetNodeId, TSubclassOf<ADungeonPortal> PortalClass)
{
	if (!HasAuthority() || TargetNodeId == INDEX_NONE || !PortalClass)
	{
		return false;
	}

	TArray<TPair<int32, ADungeonPortal*>> Replacements;
	for (int32 Index = 0; Index < Connections.Num(); ++Index)
	{
		const FDungeonConnectionStruct& Connection = Connections[Index];
		if (Connection.TargetNodeId != TargetNodeId)
		{
			continue;
		}
		ADungeonPortal* OldPortal = Cast<ADungeonPortal>(Connection.Connector);
		if (!IsValid(OldPortal))
		{
			continue;
		}
		const FTransform Transform = OldPortal->GetActorTransform();
		ADungeonPortal* NewPortal = GetWorld()->SpawnActorDeferred<ADungeonPortal>(PortalClass, Transform);
		if (!NewPortal)
		{
			for (const TPair<int32, ADungeonPortal*>& Replacement : Replacements)
			{
				Replacement.Value->Destroy();
			}
			return false;
		}
		NewPortal->TargetNodeId = TargetNodeId;
		NewPortal->FinishSpawning(Transform);
		NewPortal->SetActive(OldPortal->bActive);
		Replacements.Emplace(Index, NewPortal);
	}

	for (const TPair<int32, ADungeonPortal*>& Replacement : Replacements)
	{
		FDungeonConnectionStruct& Connection = Connections[Replacement.Key];
		ADungeonPortal* OldPortal = CastChecked<ADungeonPortal>(Connection.Connector);
		Connection.Connector = Replacement.Value;
		SpawnedActors.RemoveAll([OldPortal](const TObjectPtr<AActor>& Actor)
		{
			return Actor.Get() == OldPortal;
		});
		SpawnedActors.Add(Replacement.Value);
		DespawnContentActor(OldPortal);
	}
	return !Replacements.IsEmpty();
}

void ADungeonGenerator::GenerateDungeon()
{
	if (!HasAuthority())
	{
		UE_LOG(LogDungeonGeneration, Log, TEXT("GenerateDungeon: skipped — not authoritative (client)"));
		return;
	}
	GeneratePortalGraph();
}

void ADungeonGenerator::GeneratePortalGraph()
{
	const bool bNeedsRoomSet = !Layout.bStartRoomOnly
		&& Layout.IntermediateRoomCount > Layout.FinalRooms.Num() - 1;
	if (!Layout.StartRoomClass || (bNeedsRoomSet && (!Layout.RoomSet || Layout.RoomSet->Rooms.IsEmpty()))
		|| (!Layout.bStartRoomOnly && (Layout.FinalRooms.IsEmpty() || !Layout.FinalRooms.Last()))
		|| Layout.MaxPortalsPerRoom < 1 || Layout.MaxPortalsPerRoom > 2
		|| Layout.MaxNodesPerDepth < 1 || Layout.IntermediateRoomCount < 0
		|| Layout.FinalRooms.Num() - 1 > Layout.IntermediateRoomCount)
	{
		UE_LOG(LogDungeonGeneration, Error, TEXT("Portal graph: invalid start, room set, end, or graph limits"));
		OnDungeonGenerated.Broadcast(false);
		return;
	}

	struct FNode
	{
		int32 Id = INDEX_NONE;
		FName Type;
		TSubclassOf<ADungeonRoomBase> RoomClass;
		ADungeonRoomBase* Room = nullptr;
	};
	const int32 StreamSeed = BaseSeed;
	RandomStream.Initialize(StreamSeed);
	TArray<FNode> Nodes;
	TArray<TArray<int32>> NodeLayers;
	const int32 FinalDepth = Layout.bStartRoomOnly ? 0 : Layout.IntermediateRoomCount + 1;
	for (int32 Depth = 0; Depth <= FinalDepth; ++Depth)
	{
		const int32 PreviousWidth = Depth == 0 ? 1 : NodeLayers.Last().Num();
		const int32 ForcedStart = FinalDepth - Layout.FinalRooms.Num() + 1;
		const bool bForced = Depth == FinalDepth || (Depth >= ForcedStart && Layout.FinalRooms.Num() > 1);
		const int32 Width = ChoosePortalLayerWidth(Layout, Depth, PreviousWidth, bForced, RandomStream);
		TArray<int32>& Layer = NodeLayers.AddDefaulted_GetRef();
		auto FailLayer = [&]()
		{
			for (int32 NodeId : Layer)
			{
				if (IsValid(Nodes[NodeId].Room)) Nodes[NodeId].Room->Destroy();
			}
			ClearGeneration();
			OnDungeonGenerated.Broadcast(false);
		};
		for (int32 Index = 0; Index < Width; ++Index)
		{
			FNode& Node = Nodes.AddDefaulted_GetRef();
			Node.Id = Nodes.Num() - 1;
			if (Depth == 0)
			{
				Node.RoomClass = Layout.StartRoomClass;
				Node.Type = TEXT("Start");
			}
			else if (bForced)
			{
				Node.RoomClass = Layout.FinalRooms[Depth - ForcedStart];
				Node.Type = Depth == FinalDepth ? FName(TEXT("End")) : FName(TEXT("Boss"));
			}
			else
			{
				int32 TotalWeight = 0;
				for (const FDungeonRoomPoolEntryStruct& Entry : Layout.RoomSet->Rooms) TotalWeight += FMath::Max(1, Entry.Weight);
				int32 Roll = RandomStream.RandRange(0, TotalWeight - 1);
				for (const FDungeonRoomPoolEntryStruct& Entry : Layout.RoomSet->Rooms)
				{
					Roll -= FMath::Max(1, Entry.Weight);
					if (Roll < 0) { Node.RoomClass = Entry.RoomClass; Node.Type = TEXT("Normal"); break; }
				}
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Node.Room = Node.RoomClass
				? GetWorld()->SpawnActor<ADungeonRoomBase>(Node.RoomClass, GetActorTransform(), Params) : nullptr;
			if (!Node.Room || !Node.Room->RoomBounds)
			{
				UE_LOG(LogDungeonGeneration, Error, TEXT("Portal graph: failed to spawn room at depth %d, slot %d"), Depth, Index);
				if (IsValid(Node.Room)) Node.Room->Destroy();
				FailLayer();
				return;
			}
			// The room's own type wins over the slot type (portal styles match on it)
			for (UActorComponent* Component : Node.Room->GetComponents())
			{
				if (Component && Component->GetClass()->ImplementsInterface(UDungeonRoomTypeProvider::StaticClass()))
				{
					Node.Type = IDungeonRoomTypeProvider::Execute_GetDungeonRoomType(Component);
					break;
				}
			}
			Layer.Add(Node.Id);
		}

		// Keep every actor origin in this depth on the same X. Separate different-sized
		// rooms along Y, using their authored world-space bounds rather than a fixed cell.
		for (int32 Index = 1; Index < Layer.Num(); ++Index)
		{
			ADungeonRoomBase* Previous = Nodes[Layer[Index - 1]].Room;
			ADungeonRoomBase* Room = Nodes[Layer[Index]].Room;
			const double PreviousTop = Previous->RoomBounds->Bounds.GetBox().Max.Y;
			const double CurrentBottom = Room->RoomBounds->Bounds.GetBox().Min.Y;
			Room->SetActorLocation(Room->GetActorLocation() + FVector(0.0, PreviousTop + 500.0 - CurrentBottom, 0.0));
			Room->RoomBounds->UpdateComponentToWorld();
		}

		if (Depth > 0)
		{
			double PreviousRight = PlacedRooms[0]->RoomBounds->Bounds.GetBox().Max.X;
			for (const ADungeonRoomBase* Previous : PlacedRooms)
			{
				PreviousRight = FMath::Max(PreviousRight, Previous->RoomBounds->Bounds.GetBox().Max.X);
			}
			double LayerLeft = Nodes[Layer[0]].Room->RoomBounds->Bounds.GetBox().Min.X;
			for (int32 NodeId : Layer)
			{
				LayerLeft = FMath::Min(LayerLeft, Nodes[NodeId].Room->RoomBounds->Bounds.GetBox().Min.X);
			}
			const double DeltaX = PreviousRight + 500.0 - LayerLeft;
			for (int32 NodeId : Layer)
			{
				ADungeonRoomBase* Room = Nodes[NodeId].Room;
				Room->SetActorLocation(Room->GetActorLocation() + FVector(DeltaX, 0.0, 0.0));
				Room->RoomBounds->UpdateComponentToWorld();
			}
		}

		for (int32 Index = 0; Index < Layer.Num(); ++Index)
		{
			const ADungeonRoomBase* Room = Nodes[Layer[Index]].Room;
			const FBox Bounds = Room->RoomBounds->Bounds.GetBox().ExpandBy(100.0);
			for (const ADungeonRoomBase* Existing : PlacedRooms)
			{
				if (Bounds.Intersect(Existing->RoomBounds->Bounds.GetBox()))
				{
					UE_LOG(LogDungeonGeneration, Error, TEXT("Portal graph: room bounds overlap at node %d"), Layer[Index]);
					FailLayer();
					return;
				}
			}
			for (int32 Earlier = 0; Earlier < Index; ++Earlier)
			{
				if (Bounds.Intersect(Nodes[Layer[Earlier]].Room->RoomBounds->Bounds.GetBox()))
				{
					UE_LOG(LogDungeonGeneration, Error, TEXT("Portal graph: room bounds overlap at node %d"), Layer[Index]);
					FailLayer();
					return;
				}
			}
		}
		for (int32 NodeId : Layer) AddPlacedRoom(Nodes[NodeId].Room, NodeId);
		if (Depth == 0) StartRoom = Nodes[Layer[0]].Room;
	}

	for (int32 Depth = 0; Depth < FinalDepth; ++Depth)
	{
		const TArray<int32>& Parents = NodeLayers[Depth];
		const TArray<int32>& NextLayer = NodeLayers[Depth + 1];
		TArray<TArray<int32>> Targets;
		Targets.SetNum(Parents.Num());
		// Give each parent an exit, then ensure every child is reachable. A layer can converge.
		for (int32 Parent = 0; Parent < Parents.Num(); ++Parent) Targets[Parent].Add(NextLayer[Parent % NextLayer.Num()]);
		for (int32 Child = 0; Child < NextLayer.Num(); ++Child)
		{
			bool bConnected = false;
			for (const TArray<int32>& Edges : Targets) bConnected |= Edges.Contains(NextLayer[Child]);
			if (!bConnected)
			{
				const int32 Parent = Child % Parents.Num();
				if (Targets[Parent].Num() >= Layout.MaxPortalsPerRoom) { ClearGeneration(); OnDungeonGenerated.Broadcast(false); return; }
				Targets[Parent].Add(NextLayer[Child]);
			}
		}
		for (int32 Parent = 0; Parent < Parents.Num(); ++Parent)
		{
			ADungeonRoomBase* From = Nodes[Parents[Parent]].Room;
			TArray<UDungeonPortalPointComponent*> Points;
			From->GetComponents<UDungeonPortalPointComponent>(Points);
			for (int32 Slot = 0; Slot < Targets[Parent].Num(); ++Slot)
			{
				const FNode& To = Nodes[Targets[Parent][Slot]];
				TSubclassOf<ADungeonPortal> PortalClass = ADungeonPortal::StaticClass();
				for (const FDungeonPortalStyle& Style : Layout.PortalStyles)
				{
					if (Style.DestinationType == To.Type && Style.PortalClass) { PortalClass = Style.PortalClass; break; }
				}
				FTransform PortalTransform = From->GetActorTransform();
				PortalTransform.SetLocation(From->GetActorTransform().TransformPosition(
					FVector(From->RoomDimensions.Depth * 0.75f, (Slot == 0 ? -1.f : 1.f) * From->RoomDimensions.Width * 0.25f, 100.f)));
				for (UDungeonPortalPointComponent* Point : Points)
				{
					if (Point && Point->Slot == Slot) { PortalTransform = Point->GetComponentTransform(); break; }
				}
				ADungeonPortal* Portal = GetWorld()->SpawnActorDeferred<ADungeonPortal>(PortalClass, PortalTransform);
				if (!Portal) { ClearGeneration(); OnDungeonGenerated.Broadcast(false); return; }
				Portal->TargetNodeId = To.Id;
				Portal->FinishSpawning(PortalTransform);
				SpawnedActors.Add(Portal);
				FDungeonConnectionStruct& Connection = Connections.AddDefaulted_GetRef();
				Connection.FromRoom = From;
				Connection.ToRoom = To.Room;
				Connection.Connector = Portal;
				Connection.TargetNodeId = To.Id;
			}
		}
	}
	PopulateGlobalContent(EDungeonContentCategoryType::Puzzle, Layout.PuzzleSet, Layout.PuzzleCount);
	PopulateGlobalContent(EDungeonContentCategoryType::SecretMerchant, Layout.SecretMerchantSet, Layout.SecretMerchantCount);
	RebuildNavigation();
	OnDungeonGenerated.Broadcast(true);
}

void ADungeonGenerator::AddPlacedRoom(ADungeonRoomBase* Room, int32 StableRoomId)
{
	if (!IsValid(Room)) return;
	const int32 RoomId = StableRoomId;
	SpawnedActors.Add(Room);
	PlacedRooms.Add(Room);

	PopulateLocalContent(Room);

	// Portal rooms reach this point only after their layer was moved to its final location.
	// Keep the decoration stream independent from the layout/content random stream.
	TArray<UActorComponent*> Components;
	Room->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (Component && Component->GetClass()->ImplementsInterface(UDungeonRoomPlacementListener::StaticClass()))
		{
			IDungeonRoomPlacementListener::Execute_OnDungeonRoomPlaced(Component, BaseSeed, RoomId);
		}
	}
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
