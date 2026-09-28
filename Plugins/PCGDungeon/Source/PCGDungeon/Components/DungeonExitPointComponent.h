#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "Rooms/Enum/DungeonRoomSideType.h"
#include "DungeonExitPointComponent.generated.h"

/**
 * Marks a socket on a room where the generator may attach the next room or a door/closing wall.
 * Place one as a child component (in the room Blueprint) at each opening, oriented so +X points
 * outward through the opening.
 */
UCLASS(ClassGroup = "Dungeon", meta = (BlueprintSpawnableComponent))
class PCGDUNGEON_API UDungeonExitPointComponent : public UArrowComponent
{
	GENERATED_BODY()

public:
	UDungeonExitPointComponent();

	// Which side of the owning room this socket represents. Set by ADungeonRoomBase::RebuildExitPoints;
	// the generator uses this to know that a newly-spawned room's Back exit is the one it was just
	// connected through, not a genuinely open exit.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	EDungeonRoomSideType Side = EDungeonRoomSideType::Back;
};
