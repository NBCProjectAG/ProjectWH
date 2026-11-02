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

UCLASS()
class PCGDUNGEON_API ADungeonTestGridCrossRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestGridCrossRoom()
	{
		ExitSides = { EDungeonRoomSideType::Back, EDungeonRoomSideType::Front,
			EDungeonRoomSideType::Left, EDungeonRoomSideType::Right };
	}
};

UCLASS()
class PCGDUNGEON_API ADungeonTestGridCornerRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestGridCornerRoom() { ExitSides = { EDungeonRoomSideType::Back, EDungeonRoomSideType::Left }; }
};

UCLASS()
class PCGDUNGEON_API ADungeonTestGridTerminalRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestGridTerminalRoom() { ExitSides = { EDungeonRoomSideType::Back }; }
};

UCLASS()
class PCGDUNGEON_API ADungeonTestPortalWideRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestPortalWideRoom()
	{
		RoomDimensions.Depth = 900.f;
		RoomDimensions.Width = 700.f;
	}
};

UCLASS()
class PCGDUNGEON_API ADungeonTestPortalNarrowRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	ADungeonTestPortalNarrowRoom()
	{
		RoomDimensions.Depth = 350.f;
		RoomDimensions.Width = 250.f;
	}
};

/** Simulates a Blueprint Construction Script that changes the declared footprint after validation. */
UCLASS()
class PCGDUNGEON_API ADungeonTestGridInvalidConstructionRoom : public ADungeonRoomBase
{
	GENERATED_BODY()
public:
	virtual void OnConstruction(const FTransform& Transform) override
	{
		Super::OnConstruction(Transform);
		RoomDimensions.Depth += 5.f;
	}
};
