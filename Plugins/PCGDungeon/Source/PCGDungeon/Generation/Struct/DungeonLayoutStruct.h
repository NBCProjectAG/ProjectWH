#pragma once

#include "CoreMinimal.h"
#include "DungeonLayoutStruct.generated.h"

class ADungeonRoomBase;
class ADungeonClosingWall;
class UDungeonRoomSet;
class UDungeonContentSet;

/**
 * Everything one generation needs besides the seed — which rooms, how many, what connects them and
 * what content fills them. The game builds one per floor and hands it to ADungeonGenerator::GenerateWithLayout.
 */
USTRUCT(BlueprintType)
struct FDungeonLayoutStruct
{
	GENERATED_BODY()

	// --- Rooms ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	// Catalog of middle rooms to draw from — see UDungeonRoomSet.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TObjectPtr<UDungeonRoomSet> RoomSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms", meta = (ClampMin = "0"))
	int32 RoomCount = 10;

	// Placed in order after the middle rooms, each attached to the previous one; the last one is the end
	// of the dungeon. Attached to the deepest open exit the layout allows. If the whole chain can't be
	// placed, the generation is retried (see ADungeonGenerator::MaxGenerationAttempts).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TArray<TSubclassOf<ADungeonRoomBase>> FinalRooms;

	// Spawned at every connection between two rooms (a door, an archway...). None = bare opening.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<AActor> ConnectorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Rooms")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

	// --- Content: "local fill" categories — placed when each room is placed. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> MonsterSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> TreasureSet;

	// Legacy trap pool, used only for floor zones when FloorTrapSet is unset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> TrapSet;

	/** Floor trap pool. If unset, floor zones use the legacy TrapSet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> FloorTrapSet;

	/** Wall trap pool. Wall zones require this or a zone-level TrapSetOverride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> WallTrapSet;

	// Chance [0,1] that a Treasure or Trap zone spawns something. Monster zones use their own count range.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocalContentSpawnChance = 0.5f;

	// --- Content: "global selection" categories — picked once across the whole dungeon, after every
	// room is placed, up to a fixed count. ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> PuzzleSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0"))
	int32 PuzzleCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content")
	TObjectPtr<UDungeonContentSet> SecretMerchantSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Content", meta = (ClampMin = "0"))
	int32 SecretMerchantCount = 1;
};
