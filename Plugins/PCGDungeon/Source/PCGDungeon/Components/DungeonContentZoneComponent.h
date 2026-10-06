#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonContentZoneComponent.generated.h"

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

	// Roll a count in this range when the room is placed. Zero allows an empty zone.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Monster", meta = (ClampMin = "0", EditCondition = "Category == EDungeonContentCategoryType::Monster", EditConditionHides))
	int32 MinSpawnCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Monster", meta = (ClampMin = "0", EditCondition = "Category == EDungeonContentCategoryType::Monster", EditConditionHides))
	int32 MaxSpawnCount = 1;

	/** Find a clear floor point in this zone for both generation and room-driven spawning. */
	bool FindSpawnPoint(const FRandomStream& RandomStream, float ClearanceRadius, int32 MaxAttempts,
		float FloorSearchDepth, FVector& OutPoint) const;
};
