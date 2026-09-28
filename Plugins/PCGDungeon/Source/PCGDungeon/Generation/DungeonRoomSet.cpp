#include "Generation/DungeonRoomSet.h"

TSubclassOf<ADungeonRoomBase> UDungeonRoomSet::PickRandomRoomClass(const FRandomStream& RandomStream) const
{
	int32 TotalWeight = 0;
	for (const FDungeonRoomPoolEntryStruct& Entry : Rooms)
	{
		TotalWeight += FMath::Max(Entry.Weight, 1);
	}

	if (TotalWeight <= 0)
	{
		return nullptr;
	}

	int32 Roll = RandomStream.RandRange(0, TotalWeight - 1);
	for (const FDungeonRoomPoolEntryStruct& Entry : Rooms)
	{
		const int32 EntryWeight = FMath::Max(Entry.Weight, 1);
		if (Roll < EntryWeight)
		{
			return Entry.RoomClass;
		}
		Roll -= EntryWeight;
	}

	return Rooms.Last().RoomClass;
}
