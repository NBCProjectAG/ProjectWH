#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DungeonRoomPlacementListener.generated.h"

/** Implement on a room component that needs the room's final transform and stable node id. */
UINTERFACE(MinimalAPI)
class UDungeonRoomPlacementListener : public UInterface
{
	GENERATED_BODY()
};

class PCGDUNGEON_API IDungeonRoomPlacementListener
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon|Generation")
	void OnDungeonRoomPlaced(int32 DungeonSeed, int32 RoomId);
};
