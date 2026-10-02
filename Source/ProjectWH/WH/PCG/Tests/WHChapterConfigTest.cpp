#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "WH/PCG/WHDungeonConfigData.h"
#include "WH/PCG/WHFloorModeData.h"
#include "Connectors/DungeonDoor.h"
#include "Rooms/DungeonRoomBase.h"
#include "Rooms/DungeonBossRoom.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChapterConfigTest, "ProjectWH.Dungeon.ChapterConfiguration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWHChapterConfigTest::RunTest(const FString& Parameters)
{
	UWHDungeonConfigData* Config = NewObject<UWHDungeonConfigData>();
	UWHFloorModeData* Cave = NewObject<UWHFloorModeData>(Config);
	UWHFloorModeData* Field = NewObject<UWHFloorModeData>(Config);
	UWHFloorModeData* Final = NewObject<UWHFloorModeData>(Config);
	Config->Chapters.SetNum(2);
	FWHChapterConfig& FirstChapter = Config->Chapters[0];
	FWHChapterConfig& SecondChapter = Config->Chapters[1];

	FWHFloorModeEntry CaveEntry;
	CaveEntry.FloorMode = Cave;
	FWHFloorModeEntry FieldEntry;
	FieldEntry.FloorMode = Field;
	FWHFloorModeEntry FinalEntry;
	FinalEntry.FloorMode = Final;
	FirstChapter.NormalFloorRooms = { CaveEntry, FieldEntry };
	FirstChapter.ChapterFinalFloorRooms.Add(FinalEntry);
	SecondChapter.NormalFloorRooms.Add(FieldEntry);
	SecondChapter.ChapterFinalFloorRooms.Add(FinalEntry);

	for (int32 Floor = 1; Floor <= 6; ++Floor)
	{
		const FWHChapterConfig* ExpectedChapter = Floor <= 3 ? &FirstChapter : &SecondChapter;
		TestTrue(FString::Printf(TEXT("Floor %d chapter"), Floor), Config->GetChapterForFloor(Floor, 3) == ExpectedChapter);
		const auto Candidates = Config->GetModeCandidatesForFloor(Floor, 3);
		const int32 ExpectedCount = Floor < 3 ? 2 : 1;
		TestEqual(FString::Printf(TEXT("Floor %d candidate count"), Floor), Candidates.Num(), ExpectedCount);
	}
	TestTrue(TEXT("Floor 3 uses first chapter final entry"), Config->GetEntryForFloor(3, 3, 0)->FloorMode == Final);
	TestTrue(TEXT("Floor 4 uses second chapter normal entry"), Config->GetEntryForFloor(4, 3, 0)->FloorMode == Field);
	TestTrue(TEXT("Floor 6 uses second chapter final entry"), Config->GetEntryForFloor(6, 3, 0)->FloorMode == Final);
	TestTrue(TEXT("Out-of-range floor has no candidates"), Config->GetModeCandidatesForFloor(7, 3).IsEmpty());
	TestNull(TEXT("Out-of-range floor has no entry"), Config->GetEntryForFloor(7, 3, 0));

	Config->StartRoomClass = ADungeonRoomBase::StaticClass();
	Config->BonfireRoomClass = ADungeonRoomBase::StaticClass();
	Config->DoorClass = ADungeonDoor::StaticClass();
	FirstChapter.StartRoomClass = ADungeonBossRoom::StaticClass();
	FirstChapter.BonfireRoomClass = ADungeonBossRoom::StaticClass();
	FDungeonLayoutStruct Layout = Config->MakeLayout(Cave, &FirstChapter, &FirstChapter.NormalFloorRooms[0]);
	TestEqual(TEXT("Chapter start room is used"), Layout.StartRoomClass.Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Chapter bonfire room is used"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Global door is used"), Layout.ConnectorClass.Get(), ADungeonDoor::StaticClass());

	Cave->StartRoomClass = ADungeonRoomBase::StaticClass();
	Cave->BonfireRoomClass = ADungeonRoomBase::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstChapter, &FirstChapter.NormalFloorRooms[0]);
	TestEqual(TEXT("Mode start room overrides chapter"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	TestEqual(TEXT("Mode bonfire room overrides chapter"), Layout.FinalRooms.Last().Get(), ADungeonRoomBase::StaticClass());

	FirstChapter.NormalFloorRooms[0].StartRoomClass = ADungeonBossRoom::StaticClass();
	FirstChapter.NormalFloorRooms[0].BonfireRoomClass = ADungeonBossRoom::StaticClass();
	FirstChapter.NormalFloorRooms[0].DoorClass = ADungeonDoor::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstChapter, &FirstChapter.NormalFloorRooms[0]);
	TestEqual(TEXT("Entry start room overrides mode"), Layout.StartRoomClass.Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Entry bonfire room overrides mode"), Layout.FinalRooms.Last().Get(), ADungeonBossRoom::StaticClass());
	TestEqual(TEXT("Entry door class is selected"), Layout.ConnectorClass.Get(), ADungeonDoor::StaticClass());

	// The same mode asset in another entry can have a different start room.
	FirstChapter.NormalFloorRooms[1].FloorMode = Cave;
	FirstChapter.NormalFloorRooms[1].StartRoomClass = ADungeonRoomBase::StaticClass();
	Layout = Config->MakeLayout(Cave, &FirstChapter, Config->GetEntryForFloor(1, 3, 1));
	TestEqual(TEXT("Repeated mode uses its selected entry"), Layout.StartRoomClass.Get(), ADungeonRoomBase::StaticClass());
	return true;
}

#endif
