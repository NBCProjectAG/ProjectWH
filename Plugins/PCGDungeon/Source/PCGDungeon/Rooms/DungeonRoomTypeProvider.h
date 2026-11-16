#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DungeonRoomTypeProvider.generated.h"

/**
 * Implement on a room component that knows what kind of room it is.
 * The portal graph asks each spawned room for its type and matches it against FDungeonPortalStyle::DestinationType.
 * Rooms without a provider fall back to the slot type (Start / Normal / Boss / End).
 */
UINTERFACE(MinimalAPI)
class UDungeonRoomTypeProvider : public UInterface
{
	GENERATED_BODY()
};

class PCGDUNGEON_API IDungeonRoomTypeProvider
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "Dungeon|Generation")
	FName GetDungeonRoomType() const;
};
