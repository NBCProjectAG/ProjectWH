#include "WHDungeonConfigData.h"
#include "WHFloorModeData.h"
#include "Connectors/DungeonDoor.h"

FDungeonLayoutStruct UWHDungeonConfigData::MakeLayout(const UWHFloorModeData* Mode) const
{
	FDungeonLayoutStruct Layout;
	Layout.StartRoomClass = StartRoomClass;
	Layout.ClosingWallClass = ClosingWallClass;
	if (!Mode)
	{
		return Layout;
	}

	Layout.RoomSet = Mode->RoomSet;
	Layout.RoomCount = Mode->RoomCount;
	Layout.FinalRooms = Mode->PreBonfireRooms;
	Layout.FinalRooms.Add(BonfireRoomClass);
	Layout.ConnectorClass = Mode->Progression == EWHRoomProgressionType::LockedRooms ? TSubclassOf<AActor>(DoorClass) : PassageClass;

	Layout.MonsterSet = Mode->MonsterSet;
	Layout.TreasureSet = Mode->TreasureSet;
	Layout.TrapSet = Mode->TrapSet;
	Layout.LocalContentSpawnChance = Mode->LocalContentSpawnChance;
	Layout.PuzzleSet = Mode->PuzzleSet;
	Layout.PuzzleCount = Mode->PuzzleCount;
	Layout.SecretMerchantSet = Mode->SecretMerchantSet;
	Layout.SecretMerchantCount = Mode->SecretMerchantCount;
	return Layout;
}
