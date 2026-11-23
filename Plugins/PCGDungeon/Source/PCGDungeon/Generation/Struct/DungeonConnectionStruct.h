#pragma once

#include "CoreMinimal.h"
#include "DungeonConnectionStruct.generated.h"

class ADungeonRoomBase;

/** One portal connection between generated rooms. */
USTRUCT(BlueprintType)
struct FDungeonConnectionStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<ADungeonRoomBase> FromRoom = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<ADungeonRoomBase> ToRoom = nullptr;

	// Portal that leads to ToRoom.
	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<AActor> Connector = nullptr;

	/** Stable index in this generation's node list; destination is never chosen at portal use time. */
	UPROPERTY(BlueprintReadOnly, Category="Dungeon|Portal")
	int32 TargetNodeId = INDEX_NONE;

};
