#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonGenerator.generated.h"

class ADungeonRoomBase;
class ADungeonBossRoom;
class ADungeonDoor;
class ADungeonClosingWall;
class UDungeonExitPointComponent;
class UDungeonContentZoneComponent;
class UDungeonRoomSet;
class UDungeonContentSet;

UCLASS()
class PCGDUNGEON_API ADungeonGenerator : public AActor
{
	GENERATED_BODY()

public:
	ADungeonGenerator();

	// --- Asset sockets: assign Blueprint subclasses here. No meshes/logic beyond this needed to run. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	// Catalog of room types to draw from — see UDungeonRoomSet.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TObjectPtr<UDungeonRoomSet> RoomSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonBossRoom> BossRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonDoor> DoorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

	// --- Generation settings ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation")
	int32 RoomCount = 10;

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

	// Delay between spawning each room, so generation doesn't spike a single frame.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation", meta = (ClampMin = "0.0"))
	float GenerationStepInterval = 0.01f;

	// Local-space offset (from the exit socket) at which doors and closing walls are placed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Generation")
	FVector ConnectorOffset = FVector(50.f, 0.f, 250.f);

	// --- Content: "local fill" categories — rolled independently the moment each room is placed. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> MonsterSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> TreasureSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> TrapSet;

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

	// Chance [0,1] that any single local-fill zone spawns something at all.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocalContentSpawnChance = 0.5f;

	// --- Content: "global selection" categories — picked once across the whole dungeon, after every
	// room is placed, up to a fixed count (unlike local fill, this needs the full room list first). ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> PuzzleSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0"))
	int32 PuzzleCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> SecretMerchantSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0"))
	int32 SecretMerchantCount = 1;

	// Destroys everything from the previous run (if any) and generates a new dungeon. Callable from
	// the Details panel in-editor, without entering PIE.
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Dungeon")
	void RegenerateDungeon();

	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	void GenerateDungeon();

	// Spawn/despawn a content actor. Default just does GetWorld()->SpawnActor / AActor::Destroy —
	// override in a subclass to route it through an object pool instead (e.g. for monsters). Every
	// content actor and every structural actor this generator spawns goes through DespawnContentActor
	// on cleanup, regardless of which path created it; an override can tell them apart by class/tag.
	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon")
	AActor* SpawnContentActor(TSubclassOf<AActor> ContentClass, const FTransform& Transform);

	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon")
	void DespawnContentActor(AActor* ContentActor);

protected:
	virtual void BeginPlay() override;

private:
	void ClearGeneration();
	void GenerateNextRoom();
	void FinishGeneration();
	void RebuildNavigation();

	// "Local fill" — called right after Room is placed.
	void PopulateLocalContent(ADungeonRoomBase* Room);
	void PopulateRoomContentForCategory(ADungeonRoomBase* Room, EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet);

	// "Global selection" — called once, after every room is placed. Returns how many were spawned.
	int32 PopulateGlobalContent(EDungeonContentCategoryType Category, UDungeonContentSet* ContentSet, int32 Count);

	// Random X/Y inside Zone, dropped onto the floor below and checked for clearance. False if no clear
	// spot was found within MaxContentPlacementAttempts (the zone is skipped for this generation).
	bool FindSpawnPointInZone(const UDungeonContentZoneComponent* Zone, FVector& OutPoint) const;

	FTransform ComputeConnectorTransform(const UDungeonExitPointComponent* ExitPoint) const;

	FRandomStream RandomStream;

	// Exits on already-placed rooms that nothing is connected to yet.
	TArray<TWeakObjectPtr<UDungeonExitPointComponent>> OpenExits;

	// Exits that successfully connected two rooms — a door gets spawned at each.
	TArray<TWeakObjectPtr<UDungeonExitPointComponent>> ConfirmedConnections;

	// Every actor this generator has spawned, so a regenerate can clear them before starting over.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	int32 RoomsRemaining = 0;
	FTimerHandle GenerationStepTimerHandle;

	// Baseline profiling for the "spawn everything up front" approach — compare against once content
	// spawning is switched to lazy/on-room-entry.
	double ContentSpawnTimeAccumulatedSeconds = 0.0;
	int32 ContentActorsSpawnedCount = 0;
};
