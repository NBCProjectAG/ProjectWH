#pragma once

#include "CoreMinimal.h"
#include "DungeonConnectionStruct.generated.h"

class ADungeonRoomBase;

/** One passage between two placed rooms. FromRoom is the room that was already there, ToRoom the one attached to it. */
USTRUCT(BlueprintType)
struct FDungeonConnectionStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<ADungeonRoomBase> FromRoom = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<ADungeonRoomBase> ToRoom = nullptr;

	// The Layout's ConnectorClass instance at this passage (null if ConnectorClass is None).
	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<AActor> Connector = nullptr;

	// A second door facing the attached room's Back exit. Only spawned for door connectors.
	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<AActor> BackConnector = nullptr;

	/** Stable index in this generation's node list; destination is never chosen at portal use time. */
	UPROPERTY(BlueprintReadOnly, Category="Dungeon|Portal")
	int32 TargetNodeId = INDEX_NONE;

	// Where the two rooms meet: on the floor, facing from FromRoom into ToRoom.
	UPROPERTY(BlueprintReadOnly, Category = "Dungeon")
	FTransform Opening;
};
