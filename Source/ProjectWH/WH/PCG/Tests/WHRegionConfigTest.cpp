#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "WH/PCG/WHDungeonConfigData.h"
#include "WH/PCG/WHFloorModeData.h"
#include "Connectors/DungeonDoor.h"
#include "Rooms/DungeonRoomBase.h"
#include "Rooms/DungeonBossRoom.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHRegionConfigTest, "ProjectWH.Dungeon.RegionConfiguration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWHRegionConfigTest::RunTest(const FString& Parameters)
{
	UWHDungeonConfigData* Config = NewObject<UWHDungeonConfigData>();
	UWHFloorModeData* Cave = NewObject<UWHFloorModeData>(Config);
	UWHFloorModeData* Field = NewObject<UWHFloorModeData>(Config);
	UWHFloorModeData* Final = NewObject<UWHFloorModeData>(Config);
	Config->Regions.SetNum(2);
	FWHRegionConfig& FirstRegion = Config->Regions[0];
	FWHRegionConfig& SecondRegion = Config->Regions[1];

	FWHFloorModeEntry CaveEntry;
	CaveEntry.FloorMode = Cave;
	FWHFloorModeEntry FieldEntry;
	FieldEntry.FloorMode = Field;
	FWHFloorModeEntry FinalEntry;
	FinalEntry.FloorMode = Final;
	FirstRegion.RegionFirstFloor = { CaveEntry, FieldEntry };
	FirstRegion.RegionFinalFloor.Add(FinalEntry);
	SecondRegion.RegionFirstFloor.Add(FieldEntry);
	SecondRegion.RegionFinalFloor.Add(FinalEntry);

	TestEqual(TEXT("Two regions make four floors"), Config->GetTotalFloors(), 4);
	for (int32 Floor = 1; Floor <= 4; ++Floor)
	{
		const FWHRegionConfig* ExpectedRegion = Floor <= 2 ? &FirstRegion : &SecondRegion;
		TestTrue(FString::Printf(TEXT("Floor %d region"), Floor), Config->GetRegionForFloor(Floor) == ExpectedRegion);
		const auto Candidates = Config->GetModeCandidatesForFloor(Floor);
		const int32 ExpectedCount = Floor == 1 ? 2 : 1;
		TestEqual(FString::Printf(TEXT("Floor %d candidate count"), Floor), Candidates.Num(), ExpectedCount);
	}
	TestTrue(TEXT("Floor 2 uses first region final entry"), Config->GetEntryForFloor(2, 0)->FloorMode == Final);
	TestTrue(TEXT("Floor 3 uses second region first-floor entry"), Config->GetEntryForFloor(3, 0)->FloorMode == Field);
	TestTrue(TEXT("Floor 4 uses second region final entry"), Config->GetEntryForFloor(4, 0)->FloorMode == Final);
	TestTrue(TEXT("Out-of-range floor has no candidates"), Config->GetModeCandidatesForFloor(5).IsEmpty());
	TestNull(TEXT("Out-of-range floor has no entry"), Config->GetEntryForFloor(5, 0));

	SecondRegion.FirstFloorLore = FText::FromString(TEXT("First"));
	SecondRegion.FinalFloorLore = FText::FromString(TEXT("Final"));
	TestEqual(TEXT("Floor 3 uses first-floor lore"), Config->GetFloorLore(3).ToString(), FString(TEXT("First")));
	TestEqual(TEXT("Floor 4 uses final-floor lore"), Config->GetFloorLore(4).ToString(), FString(TEXT("Final")));
	TestTrue(TEXT("Out-of-range floor has no lore"), Config->GetFloorLore(5).IsEmpty());

	Config->StartRoomClass = ADungeonRoomBase::StaticClass();
	Config->BonfireRoomClass = ADungeonRoomBase::StaticClass();
	Config->DoorClass = ADungeonDoor::StaticClass();
	FirstRegion.StartRoomClass = ADungeonBossRoom::StaticClass();
	FirstRegion.BonfireRoomClass = ADungeonBossRoom::StaticClass();
	FDungeonLayoutStruct Layout = Config->MakeLayout(Cave, &FirstRegion, &FirstRegion.RegionFirstFloor[0]);
	TestEqual(TEXT("Region start room is used"), Layout.StartRoomClass.Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Region bonfire room is used"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Global door is used"), Layout.ConnectorClass.Get(), ADungeonDoor::StaticClass());

	Cave->StartRoomClass = ADungeonRoomBase::StaticClass();
	Cave->BonfireRoomClass = ADungeonRoomBase::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstRegion, &FirstRegion.RegionFirstFloor[0]);
	TestEqual(TEXT("Mode start room overrides region"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	TestEqual(TEXT("Mode bonfire room overrides region"), Layout.FinalRooms.Last().Get(), ADungeonRoomBase::StaticClass());

	FirstRegion.RegionFirstFloor[0].StartRoomClass = ADungeonBossRoom::StaticClass();
	FirstRegion.RegionFirstFloor[0].BonfireRoomClass = ADungeonBossRoom::StaticClass();
	FirstRegion.RegionFirstFloor[0].DoorClass = ADungeonDoor::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstRegion, &FirstRegion.RegionFirstFloor[0]);
	TestEqual(TEXT("Entry start room overrides mode"), Layout.StartRoomClass.Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Entry bonfire room overrides mode"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Entry door class is selected"), Layout.ConnectorClass.Get(), ADungeonDoor::StaticClass());

	// The same mode asset in another entry can have a different start room.
	FirstRegion.RegionFirstFloor[1].FloorMode = Cave;
	FirstRegion.RegionFirstFloor[1].StartRoomClass = ADungeonRoomBase::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstRegion, Config->GetEntryForFloor(1, 1));
	TestEqual(TEXT("Repeated mode uses its selected entry"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	return true;
}

#endif
