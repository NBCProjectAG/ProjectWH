#pragma once

#include "CoreMinimal.h"
#include "DungeonRoomPoolEntryStruct.generated.h"

class ADungeonRoomBase;

/**
 * One entry in a UDungeonRoomSet: a room and how often it should be picked relative to the others.
 * The room's type comes from the room itself (IDungeonRoomTypeProvider), not from the set.
 */
USTRUCT(BlueprintType)
struct FDungeonRoomPoolEntryStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	TSubclassOf<ADungeonRoomBase> RoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1"))
	int32 Weight = 1;
};
