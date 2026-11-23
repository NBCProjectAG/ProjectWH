#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "WH/PCG/WHDungeonConfigData.h"
#include "WH/PCG/WHFloorModeData.h"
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

	Cave->StartRoomClass = ADungeonRoomBase::StaticClass();
	Cave->BonfireRoomClass = ADungeonBossRoom::StaticClass();
	FDungeonLayoutStruct Layout = Config->MakeLayout(Cave);
	TestEqual(TEXT("Mode supplies start room"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	TestEqual(TEXT("Mode supplies bonfire room"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());

	// Reusing a mode in another entry keeps the room classes owned by that mode.
	FirstRegion.RegionFirstFloor[1].FloorMode = Cave;
	Layout = Config->MakeLayout(Config->GetEntryForFloor(1, 1)->FloorMode);
	TestEqual(TEXT("Repeated mode keeps its start room"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	TestEqual(TEXT("Repeated mode keeps its bonfire room"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());
	return true;
}

#endif
