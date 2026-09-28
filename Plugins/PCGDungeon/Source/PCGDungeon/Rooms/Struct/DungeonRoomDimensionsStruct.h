#pragma once

#include "CoreMinimal.h"
#include "DungeonRoomDimensionsStruct.generated.h"

/** A room's footprint. Exit sockets and the overlap volume are derived from these — no manual transforms. */
USTRUCT(BlueprintType)
struct FDungeonRoomDimensionsStruct
{
	GENERATED_BODY()

	// Length along the room's connection axis (local +X, Back exit to Front exit).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1.0"))
	float Depth = 500.f;

	// Width across the room (local Y, Left exit to Right exit).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1.0"))
	float Width = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1.0"))
	float Height = 400.f;
};
