#pragma once

#include "CoreMinimal.h"
#include "Rooms/DungeonRoomBase.h"
#include "DungeonBossRoom.generated.h"

/** Room type placed at the end of the generated dungeon — connects on the Back side only. */
UCLASS()
class PCGDUNGEON_API ADungeonBossRoom : public ADungeonRoomBase
{
	GENERATED_BODY()

public:
	ADungeonBossRoom();
};
