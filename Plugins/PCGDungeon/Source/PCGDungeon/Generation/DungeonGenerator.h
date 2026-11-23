#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "Generation/Struct/DungeonConnectionStruct.h"
#include "Generation/Struct/DungeonContentRecordStruct.h"
#include "DungeonGenerator.generated.h"

class ADungeonRoomBase;
class UDungeonContentZoneComponent;
class UDungeonContentSet;
class ADungeonPortal;

// bSuccess is false when portal graph generation fails.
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

	// Every placed room, in node order.
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	TArray<ADungeonRoomBase*> GetRooms() const;

	UFUNCTION(BlueprintPure, Category = "Dungeon")
	const TArray<FDungeonConnectionStruct>& GetConnections() const { return Connections; }

	/** Replace every incoming portal for one target node after the graph is generated. Keeps connection and cleanup records in sync. */
	bool ReplacePortalClassForTargetNode(int32 TargetNodeId, TSubclassOf<ADungeonPortal> PortalClass);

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
	void ClearGeneration();
	void GenerateDungeon();
	void RebuildNavigation();
	void GeneratePortalGraph();

	// Registers a generated room and its content after its final transform is known.
	void AddPlacedRoom(ADungeonRoomBase* Room, int32 StableRoomId);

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

	FRandomStream RandomStream;

	// Seed of this RegenerateDungeon call (Seed, or the roll for Seed == -1).
	int32 BaseSeed = 0;

	UPROPERTY(Transient)
	TArray<FDungeonConnectionStruct> Connections;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADungeonRoomBase>> PlacedRooms;

	UPROPERTY(Transient)
	TArray<FDungeonContentRecordStruct> ContentRecords;

	// Every actor this generator has spawned, so a regenerate can clear them before starting over.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	TWeakObjectPtr<ADungeonRoomBase> StartRoom;

	// Baseline profiling for the "spawn everything up front" approach — compare against once content
	// spawning is switched to lazy/on-room-entry.
	double ContentSpawnTimeAccumulatedSeconds = 0.0;
	int32 ContentActorsSpawnedCount = 0;
};
