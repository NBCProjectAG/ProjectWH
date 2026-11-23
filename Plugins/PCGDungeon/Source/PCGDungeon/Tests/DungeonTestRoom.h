#pragma once

#include "CoreMinimal.h"
#include "Rooms/DungeonRoomBase.h"
#include "DungeonTestRoom.generated.h"

/** Minimal concrete room used only by automation tests — ADungeonRoomBase itself is Abstract. */
UCLASS()
class PCGDUNGEON_API ADungeonTestRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
};

UCLASS()
class PCGDUNGEON_API ADungeonTestPortalEndRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
};

UCLASS()
class PCGDUNGEON_API ADungeonTestPortalWideRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestPortalWideRoom()
	{
		RoomDimensions.Depth = 900.f;
		RoomDimensions.Width = 700.f;
	}
};

UCLASS()
class PCGDUNGEON_API ADungeonTestPortalNarrowRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestPortalNarrowRoom()
	{
		RoomDimensions.Depth = 350.f;
		RoomDimensions.Width = 250.f;
	}
};
