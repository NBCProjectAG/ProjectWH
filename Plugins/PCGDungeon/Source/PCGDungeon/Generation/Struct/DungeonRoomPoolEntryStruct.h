#pragma once

#include "CoreMinimal.h"
#include "DungeonRoomPoolEntryStruct.generated.h"

class ADungeonRoomBase;

/** One entry in a UDungeonRoomSet: a room type and how often it should be picked relative to the others. */
USTRUCT(BlueprintType)
struct FDungeonRoomPoolEntryStruct
{
	GENERATED_BODY()

	/** Portal appearance shown when this room is selected as a destination. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dungeon")
	FName RoomType = TEXT("Normal");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	TSubclassOf<ADungeonRoomBase> RoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1"))
	int32 Weight = 1;
};
