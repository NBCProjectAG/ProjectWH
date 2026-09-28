#include "Generation/DungeonContentSet.h"

TSubclassOf<AActor> UDungeonContentSet::PickRandomContentClass(const FRandomStream& RandomStream) const
{
	int32 TotalWeight = 0;
	for (const FDungeonContentPoolEntryStruct& Entry : Entries)
	{
		TotalWeight += FMath::Max(Entry.Weight, 1);
	}

	if (TotalWeight <= 0)
	{
		return nullptr;
	}

	int32 Roll = RandomStream.RandRange(0, TotalWeight - 1);
	for (const FDungeonContentPoolEntryStruct& Entry : Entries)
	{
		const int32 EntryWeight = FMath::Max(Entry.Weight, 1);
		if (Roll < EntryWeight)
		{
			return Entry.ContentClass;
		}
		Roll -= EntryWeight;
	}

	return Entries.Last().ContentClass;
}
