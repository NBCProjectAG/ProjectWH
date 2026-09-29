#pragma once

#include "CoreMinimal.h"
#include "DungeonRoomSideType.generated.h"

/** Which side of a room's footprint an exit sits on. Position and outward-facing rotation are both derived from this. */
UENUM(BlueprintType)
enum class EDungeonRoomSideType : uint8
{
	// Local -X. Used to connect this room to whatever it was placed from.
	Back	UMETA(DisplayName = "Back"),
	// Local +X. Extends the dungeon further.
	Front	UMETA(DisplayName = "Front"),
	// Local -Y.
	Left	UMETA(DisplayName = "Left"),
	// Local +Y.
	Right	UMETA(DisplayName = "Right"),
};
