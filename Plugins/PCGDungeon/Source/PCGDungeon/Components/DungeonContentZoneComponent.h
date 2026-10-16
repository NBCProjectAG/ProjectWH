#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonContentZoneComponent.generated.h"

class UDungeonContentSet;

UENUM(BlueprintType)
enum class EDungeonTrapPlacementSurface : uint8
{
	Floor UMETA(DisplayName = "Floor"),
	Wall UMETA(DisplayName = "Wall")
};

/**
 * Marks a region inside a room where the generator may place content (monsters, treasure, traps,
 * puzzles, a secret merchant...). Place one as a child component in the room Blueprint, sized to
 * the area content is allowed to appear in, and set Category to what it accepts. A room can have
 * several zones for different categories or areas.
 */
UCLASS(ClassGroup = "Dungeon", meta = (BlueprintSpawnableComponent))
class PCGDUNGEON_API UDungeonContentZoneComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UDungeonContentZoneComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	EDungeonContentCategoryType Category = EDungeonContentCategoryType::Monster;

	// Use the height of this box to accept a raised platform instead of requiring the room's Z=0 floor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Placement")
	bool bAllowElevatedFloor = false;

	/** Trap zones only. Floor keeps the existing downward trace; Wall traces opposite local +X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Trap", meta = (EditCondition = "Category == EDungeonContentCategoryType::Trap", EditConditionHides))
	EDungeonTrapPlacementSurface TrapPlacementSurface = EDungeonTrapPlacementSurface::Floor;

	/** Optional trap pool for this zone. Overrides the floor or wall pool from the dungeon layout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Trap", meta = (EditCondition = "Category == EDungeonContentCategoryType::Trap", EditConditionHides))
	TObjectPtr<UDungeonContentSet> TrapSetOverride;

	/** Extra wall search distance beyond this zone's outer (-X) face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Trap|Wall", meta = (ClampMin = "0.0", EditCondition = "Category == EDungeonContentCategoryType::Trap && TrapPlacementSurface == EDungeonTrapPlacementSurface::Wall", EditConditionHides))
	float WallSearchDepth = 200.f;

	/** Move the trap origin this far into the room from the wall hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Trap|Wall", meta = (ClampMin = "0.0", EditCondition = "Category == EDungeonContentCategoryType::Trap && TrapPlacementSurface == EDungeonTrapPlacementSurface::Wall", EditConditionHides))
	float WallSurfaceOffset = 5.f;

	// Roll a count in this range when the room is placed. Zero allows an empty zone.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Monster", meta = (ClampMin = "0", EditCondition = "Category == EDungeonContentCategoryType::Monster", EditConditionHides))
	int32 MinSpawnCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Monster", meta = (ClampMin = "0", EditCondition = "Category == EDungeonContentCategoryType::Monster", EditConditionHides))
	int32 MaxSpawnCount = 1;

	/** Find a clear floor point in this zone for both generation and room-driven spawning. */
	bool FindSpawnPoint(const FRandomStream& RandomStream, float ClearanceRadius, int32 MaxAttempts,
		float FloorSearchDepth, FVector& OutPoint) const;

	/** Local +X must point into the room. Returns a wall-mounted transform facing the wall normal. */
	bool FindWallSpawnTransform(const FRandomStream& RandomStream, float ClearanceRadius, int32 MaxAttempts,
		FTransform& OutTransform) const;
};
