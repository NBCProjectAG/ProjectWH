#pragma once

#include "CoreMinimal.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonContentRecordStruct.generated.h"

class ADungeonRoomBase;

/** A content actor the generator spawned, and the room it belongs to. */
USTRUCT(BlueprintType)
struct FDungeonContentRecordStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<AActor> Actor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<ADungeonRoomBase> Room = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	EDungeonContentCategoryType Category = EDungeonContentCategoryType::Monster;
};
