#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "Generation/Struct/DungeonConnectionStruct.h"
#include "Generation/Struct/DungeonContentRecordStruct.h"
#include "Generation/DungeonPlacementGrid.h"
#include "DungeonGenerator.generated.h"

class ADungeonRoomBase;
class UDungeonExitPointComponent;
class UDungeonContentZoneComponent;
class UDungeonContentSet;

// bSuccess is false when the FinalRooms chain could not be placed within MaxGenerationAttempts.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDungeonGeneratedSignature, bool, bSuccess);

UCLASS()
class PCGDUNGEON_API ADungeonGenerator : public AActor
{
	GENERATED_BODY()

public:
	ADungeonGenerator();

	// What to generate. The game overwrites this through GenerateWithLayout; set it by hand to test in-editor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	FDungeonLayoutStruct Layout;

	// --- Generation settings ---

	// -1 = random seed each run.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation")
	int32 Seed = -1;

	// The seed actually used for the most recent generation — read this after generating when
	// Seed == -1, to display/share/persist what was actually rolled.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon|Generation")
	int32 LastUsedSeed = -1;

	// How many times to retry placing a room (different exit/room pick) before giving up on that slot.
	// Caps the retry loop so a cramped layout can't hang generation.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation", meta = (ClampMin = "1"))
	int32 MaxPlacementAttemptsPerRoom = 8;

	// Whole-dungeon retries when the FinalRooms chain doesn't fit. Each retry derives its stream from the
	// seed and the attempt number, so the same seed always ends in the same dungeon.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation", meta = (ClampMin = "1"))
	int32 MaxGenerationAttempts = 5;

	// Delay between spawning each room, so generation doesn't spike a single frame.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation", meta = (ClampMin = "0.0"))
	float GenerationStepInterval = 0.01f;

	// One square room per cell. Read from StartRoomClass; every room in this layout must match it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category = "Dungeon|Generation")
	float GridCellSize = 0.f;

	// Local-space offset (from the exit socket) at which connectors and closing walls are placed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation")
	FVector ConnectorOffset = FVector(50.f, 0.f, 250.f);

	// Free radius a content spot needs (checked against anything that blocks pawns — walls, props,
	// other content). Spots that fail are re-rolled, so zones can be drawn loosely over a decorated room.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "1.0"))
	float ContentClearanceRadius = 60.f;

	// Re-rolls per zone before giving up on it for this generation.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "1"))
	int32 MaxContentPlacementAttempts = 8;

	// How far below a zone's bottom face to keep looking for floor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0.0"))
	float ContentFloorSearchDepth = 200.f;

	// Server: replaces Layout/Seed and regenerates. Nothing generates on BeginPlay — the game calls this.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dungeon")
	void GenerateWithLayout(const FDungeonLayoutStruct& InLayout, int32 InSeed);

	// Destroys everything from the previous run (if any) and generates a new dungeon from Layout/Seed.
	// Callable from the Details panel in-editor, without entering PIE.
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Dungeon")
	void RegenerateDungeon();

	// Server: fired once a generation has finished — every room, connector and content actor is in place.
	UPROPERTY(BlueprintAssignable, Category = "Dungeon")
	FDungeonGeneratedSignature OnDungeonGenerated;

	// --- Result of the current generation ---

	// The start room (null before the first generation).
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	ADungeonRoomBase* GetStartRoom() const { return StartRoom.Get(); }

	// Every placed room, in placement order (start room first, FinalRooms last).
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	TArray<ADungeonRoomBase*> GetRooms() const;

	UFUNCTION(BlueprintPure, Category = "Dungeon")
	const TArray<FDungeonConnectionStruct>& GetConnections() const { return Connections; }

	// Content actors spawned in Room for Category (destroyed ones are skipped).
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	TArray<AActor*> GetRoomContent(const ADungeonRoomBase* Room, EDungeonContentCategoryType Category) const;

	// Spawn/despawn a content actor. Default just does GetWorld()->SpawnActor / AActor::Destroy —
	// override in a subclass to route it through an object pool instead (e.g. for monsters). Every
	// content actor and every structural actor this generator spawns goes through DespawnContentActor
	// on cleanup, regardless of which path created it; an override can tell them apart by class/tag.
	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon")
	AActor* SpawnContentActor(TSubclassOf<AActor> ContentClass, const FTransform& Transform);

	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon")
	void DespawnContentActor(AActor* ContentActor);

private:
	friend struct FDungeonGridTestAccess;

	void ClearGeneration();
	void GenerateDungeon();
	void GenerateNextRoom();
	void FinishGeneration();
	void RebuildNavigation();
	void GeneratePortalGraph();

	bool ValidateGridLayout() const;
	bool ValidateGridRoom(const ADungeonRoomBase* Room, bool bRequireBack, const FString& Context) const;

	// Reserves a free cell before spawning. Temporary final rooms reserve cells too.
	ADungeonRoomBase* SpawnRoomIfFree(TSubclassOf<ADungeonRoomBase> RoomClass, UDungeonExitPointComponent* Exit);
	void ReleaseRoomCell(ADungeonRoomBase* Room);

	// Registers a placed room (depth, content) and the passage it was attached through.
	void AddPlacedRoom(ADungeonRoomBase* Room, UDungeonExitPointComponent* AttachedAt, int32 StableRoomId = INDEX_NONE);

	// Places Layout.FinalRooms as a chain off the deepest open exit that fits. False if none does.
	bool PlaceFinalRooms();

	// "Local fill" — called right after Room is placed.
	void PopulateLocalContent(ADungeonRoomBase* Room);
	void PopulateRoomContentForCategory(ADungeonRoomBase* Room, EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet);

	// "Global selection" — called once, after every room is placed. Returns how many were spawned.
	int32 PopulateGlobalContent(EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet, int32 Count);

	// Spawns ContentClass at a clear floor spot, or on a wall for wall trap zones, and records it against the room.
	bool SpawnContentInZone(const UDungeonContentZoneComponent* Zone, EDungeonContentCategoryType Category, TSubclassOf<AActor> ContentClass);

	// Random X/Y inside Zone, dropped onto the floor below and checked for clearance. False if no clear
	// spot was found within MaxContentPlacementAttempts (the zone is skipped for this generation).
	bool FindSpawnPointInZone(const UDungeonContentZoneComponent* Zone, FVector& OutPoint) const;

	FTransform ComputeConnectorTransform(const UDungeonExitPointComponent* ExitPoint) const;

	FRandomStream RandomStream;
	FDungeonPlacementGrid PlacementGrid;
	TMap<TWeakObjectPtr<ADungeonRoomBase>, FIntPoint> RoomCells;

	// Seed of this RegenerateDungeon call (Seed, or the roll for Seed == -1) and which retry we're on.
	int32 BaseSeed = 0;
	int32 GenerationAttempt = 0;

	// Exits on already-placed rooms that nothing is connected to yet.
	TArray<TWeakObjectPtr<UDungeonExitPointComponent>> OpenExits;

	// Exits that connected two rooms — a connector gets spawned at each, index-matched with Connections.
	TArray<TWeakObjectPtr<UDungeonExitPointComponent>> ConnectionExits;

	UPROPERTY(Transient)
	TArray<FDungeonConnectionStruct> Connections;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADungeonRoomBase>> PlacedRooms;

	// Rooms between the start room and each room (start = 0) — the end chain goes on the deepest one.
	TMap<TWeakObjectPtr<ADungeonRoomBase>, int32> RoomDepths;

	UPROPERTY(Transient)
	TArray<FDungeonContentRecordStruct> ContentRecords;

	// Every actor this generator has spawned, so a regenerate can clear them before starting over.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	TWeakObjectPtr<ADungeonRoomBase> StartRoom;

	int32 RoomsRemaining = 0;
	FTimerHandle GenerationStepTimerHandle;

	// Baseline profiling for the "spawn everything up front" approach — compare against once content
	// spawning is switched to lazy/on-room-entry.
	double ContentSpawnTimeAccumulatedSeconds = 0.0;
	int32 ContentActorsSpawnedCount = 0;
};
