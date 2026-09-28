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
