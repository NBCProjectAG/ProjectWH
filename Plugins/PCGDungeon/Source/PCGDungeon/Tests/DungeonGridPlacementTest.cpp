#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Generation/DungeonGenerator.h"
#include "Generation/DungeonPlacementGrid.h"
#include "Generation/DungeonRoomSet.h"
#include "Tests/DungeonTestRoom.h"
#include "Components/DungeonExitPointComponent.h"
#include "Connectors/DungeonClosingWall.h"

struct FDungeonGridTestAccess
{
	static ADungeonRoomBase* Spawn(ADungeonGenerator* Gen, UClass* Class, UDungeonExitPointComponent* Exit)
	{
		ADungeonRoomBase* Room = Gen->SpawnRoomIfFree(Class, Exit);
		if (Room) { Gen->AddPlacedRoom(Room, Exit); }
		return Room;
	}
	static void UseOnlyExit(ADungeonGenerator* Gen, UDungeonExitPointComponent* Exit) { Gen->OpenExits = { Exit }; }
	static bool PlaceFinal(ADungeonGenerator* Gen) { return Gen->PlaceFinalRooms(); }
	static int32 Occupied(ADungeonGenerator* Gen) { return Gen->PlacementGrid.Num(); }
	static void Step(ADungeonGenerator* Gen) { Gen->GenerateNextRoom(); }
	static void Clear(ADungeonGenerator* Gen) { Gen->ClearGeneration(); }
};

namespace
{
	struct FGridTestWorld
	{
		UWorld* World;
		FGridTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Editor, false);
			GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
			// Deliberately no BeginPlay: placement must also work from the editor's regenerate button.
		}
		~FGridTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	UDungeonExitPointComponent* ExitOn(ADungeonRoomBase* Room, EDungeonRoomSideType Side)
	{
		if (Room)
		{
			for (UDungeonExitPointComponent* Exit : Room->GetExitPoints())
			{
				if (Exit->Side == Side) { return Exit; }
			}
		}
		return nullptr;
	}

	ADungeonGenerator* MakeGenerator(UWorld* World, const FTransform& Transform, UClass* PoolClass)
	{
		ADungeonGenerator* Gen = World->SpawnActor<ADungeonGenerator>(ADungeonGenerator::StaticClass(), Transform);
		Gen->Layout.StartRoomClass = ADungeonTestRoom::StaticClass();
		Gen->Layout.ClosingWallClass = ADungeonClosingWall::StaticClass();
		Gen->Layout.RoomSet = NewObject<UDungeonRoomSet>(Gen);
		FDungeonRoomPoolEntryStruct Entry;
		Entry.RoomClass = PoolClass;
		Gen->Layout.RoomSet->Rooms.Add(Entry);
		Gen->Layout.RoomCount = 12;
		Gen->Seed = 12345;
		Gen->RegenerateDungeon();
		return Gen;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridCoordinatesTest, "PCGDungeon.Grid.CoordinatesAndReservations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridCoordinatesTest::RunTest(const FString& Parameters)
{
	const FTransform Start(FRotator(0, 37, 0), FVector(1234, -5678, 90));
	FDungeonPlacementGrid Grid;
	Grid.Initialize(Start, 3000);
	FIntPoint Cell;
	TestTrue(TEXT("Reserve Start before any room spawn"), Grid.TryReserve(Start, Cell));
	TestEqual(TEXT("Start is cell zero"), Cell, FIntPoint::ZeroValue);
	const FVector StartCenter = Start.TransformPosition(FVector(1500, 0, 0));
	for (int32 Quarter = 0; Quarter < 4; ++Quarter)
	{
		const FQuat Rotation = Start.GetRotation() * FRotator(0, Quarter * 90, 0).Quaternion();
		const FTransform SameCell(Rotation, StartCenter - Rotation.RotateVector(FVector(1500, 0, 0)));
		TestFalse(TEXT("Rotating the actor origin cannot bypass Start occupancy"), Grid.TryReserve(SameCell, Cell));
		const FVector NextCenter = StartCenter + Start.GetRotation().RotateVector(FVector(3000, -3000, 0));
		const FTransform Next(Rotation, NextCenter - Rotation.RotateVector(FVector(1500, 0, 0)));
		TestTrue(TEXT("Reserve cell with cardinal room rotation"), Grid.TryReserve(Next, Cell));
		TestEqual(TEXT("World translation/yaw do not change cell coordinates"), Cell, FIntPoint(1, -1));
		Grid.Release(Cell);
	}
	FTransform Invalid = Start;
	Invalid.AddToTranslation(FVector(1, 0, 0));
	TestFalse(TEXT("Off-grid positions are not rounded into cells"), Grid.TryGetCell(Invalid, Cell));
	Invalid = Start;
	Invalid.SetScale3D(FVector(2, 1, 1));
	TestFalse(TEXT("Scaled rooms are rejected"), Grid.TryGetCell(Invalid, Cell));
	Invalid = Start;
	Invalid.SetRotation(Start.GetRotation() * FRotator(10, 0, 0).Quaternion());
	TestFalse(TEXT("Tilted rooms are rejected"), Grid.TryGetCell(Invalid, Cell));
	const FQuat OffAngle = Start.GetRotation() * FRotator(0, 0.5, 0).Quaternion();
	Invalid = FTransform(OffAngle, StartCenter - OffAngle.RotateVector(FVector(1500, 0, 0)));
	TestFalse(TEXT("Non-cardinal rotation rejected even if its center is aligned"), Grid.TryGetCell(Invalid, Cell));
	Invalid = Start;
	Invalid.AddToTranslation(FVector(0, 0, 1));
	TestFalse(TEXT("A different elevation is not the same plane"), Grid.TryGetCell(Invalid, Cell));
	Grid.Reset();
	TestEqual(TEXT("Reset releases all cells"), Grid.Num(), 0);
	TestFalse(TEXT("Reset disables placement until initialized"), Grid.TryReserve(Start, Cell));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridStartProtectedTest, "PCGDungeon.Grid.StartProtectedBeforeBeginPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridStartProtectedTest::RunTest(const FString& Parameters)
{
	FGridTestWorld Fixture;
	for (int32 Quarter = 0; Quarter < 4; ++Quarter)
	{
		ADungeonGenerator* Gen = MakeGenerator(Fixture.World,
			FTransform(FRotator(0, 37 + Quarter * 90, 0), FVector(1234, 5678, 90)), ADungeonTestGridCornerRoom::StaticClass());
		ADungeonRoomBase* Room = Gen->GetStartRoom();
		if (!TestNotNull(TEXT("Start created"), Room)) { return false; }
		TestFalse(TEXT("World has not begun play"), Fixture.World->HasBegunPlay());
		UDungeonExitPointComponent* Exit = ExitOn(Room, EDungeonRoomSideType::Front);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Room = FDungeonGridTestAccess::Spawn(Gen, ADungeonTestGridCornerRoom::StaticClass(), Exit);
			if (!TestNotNull(TEXT("Free corner cell accepted"), Room)) { return false; }
			Exit = ExitOn(Room, EDungeonRoomSideType::Left);
		}
		TestNull(TEXT("Fourth corner returning to Start is rejected"),
			FDungeonGridTestAccess::Spawn(Gen, ADungeonTestGridCornerRoom::StaticClass(), Exit));
		TestEqual(TEXT("No room spawned on Start"), Gen->GetRooms().Num(), 4);
		TestEqual(TEXT("Exactly four occupied cells"), FDungeonGridTestAccess::Occupied(Gen), 4);
		FDungeonGridTestAccess::Clear(Gen);
		TestEqual(TEXT("Cleanup releases all occupancy"), FDungeonGridTestAccess::Occupied(Gen), 0);
		Gen->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridFinalRollbackTest, "PCGDungeon.Grid.FinalChainRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridFinalRollbackTest::RunTest(const FString& Parameters)
{
	FGridTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform::Identity, ADungeonTestRoom::StaticClass());
	if (!TestNotNull(TEXT("Start created"), Gen->GetStartRoom())) { return false; }
	FDungeonGridTestAccess::UseOnlyExit(Gen, ExitOn(Gen->GetStartRoom(), EDungeonRoomSideType::Front));
	Gen->Layout.FinalRooms = { ADungeonTestGridCornerRoom::StaticClass(), ADungeonTestGridCornerRoom::StaticClass(),
		ADungeonTestGridCornerRoom::StaticClass(), ADungeonTestGridCornerRoom::StaticClass() };
	TestFalse(TEXT("Looping final chain cannot occupy Start"), FDungeonGridTestAccess::PlaceFinal(Gen));
	TestEqual(TEXT("Failed chain releases its temporary reservations"), FDungeonGridTestAccess::Occupied(Gen), 1);
	TestEqual(TEXT("Failed chain commits no rooms"), Gen->GetRooms().Num(), 1);
	Gen->Layout.FinalRooms = { ADungeonTestRoom::StaticClass(), ADungeonTestGridTerminalRoom::StaticClass() };
	TestTrue(TEXT("Released cells are usable by a subsequent chain"), FDungeonGridTestAccess::PlaceFinal(Gen));
	TestEqual(TEXT("Complete chain reservations remain"), FDungeonGridTestAccess::Occupied(Gen), 3);
	TestEqual(TEXT("Complete chain commits all rooms"), Gen->GetRooms().Num(), 3);
	TestEqual(TEXT("Complete chain records both connections"), Gen->GetConnections().Num(), 2);
	FDungeonGridTestAccess::Clear(Gen);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridRegenerateTest, "PCGDungeon.Grid.SeededRegeneration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridRegenerateTest::RunTest(const FString& Parameters)
{
	FGridTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform(FRotator(0, -23, 0), FVector(700, -900, 30)),
		ADungeonTestGridCrossRoom::StaticClass());
	TArray<FTransform> FirstRun;
	for (int32 Run = 0; Run < 2; ++Run)
	{
		if (Run) { Gen->RegenerateDungeon(); }
		for (int32 Step = 0; Step <= Gen->Layout.RoomCount; ++Step) { FDungeonGridTestAccess::Step(Gen); }
		const TArray<ADungeonRoomBase*> Rooms = Gen->GetRooms();
		TestEqual(TEXT("All requested room slots placed"), Rooms.Num(), Gen->Layout.RoomCount + 1);
		TestEqual(TEXT("Occupancy has exactly one entry per room"), FDungeonGridTestAccess::Occupied(Gen), Rooms.Num());
		if (!Run)
		{
			for (ADungeonRoomBase* Room : Rooms) { FirstRun.Add(Room->GetActorTransform()); }
		}
		else
		{
			TestEqual(TEXT("Same seed gives same room count"), Rooms.Num(), FirstRun.Num());
			for (int32 Index = 0; Index < FMath::Min(Rooms.Num(), FirstRun.Num()); ++Index)
			{
				TestTrue(TEXT("Same seed reproduces the transform"), Rooms[Index]->GetActorTransform().Equals(FirstRun[Index]));
			}
		}
	}
	FDungeonGridTestAccess::Clear(Gen);

	// Optional project-asset smoke test, without hard-coding game assets into the portable plugin.
	// Command-line paths name a Start generated class and its RoomSet object.
	FString SmokeStartPath;
	FString SmokePoolPath;
	if (FParse::Value(FCommandLine::Get(), TEXT("DungeonGridSmokeStart="), SmokeStartPath)
		&& FParse::Value(FCommandLine::Get(), TEXT("DungeonGridSmokePool="), SmokePoolPath))
	{
		UClass* SmokeStart = LoadClass<ADungeonRoomBase>(nullptr, *SmokeStartPath);
		UDungeonRoomSet* SmokePool = LoadObject<UDungeonRoomSet>(nullptr, *SmokePoolPath);
		if (!TestNotNull(TEXT("Smoke Start Blueprint loaded"), SmokeStart)
			|| !TestNotNull(TEXT("Smoke RoomSet loaded"), SmokePool)) { return false; }
		Gen->Layout.StartRoomClass = SmokeStart;
		Gen->Layout.RoomSet = SmokePool;
		for (int32 Run = 0; Run < 4; ++Run)
		{
			Gen->SetActorLocationAndRotation(FVector(1234, 5678, 90), FRotator(0, 37 + Run * 90, 0));
			Gen->Seed = 12345 + Run;
			Gen->RegenerateDungeon();
			if (!TestNotNull(TEXT("Blueprint Start passes construction validation"), Gen->GetStartRoom())) { return false; }
			for (int32 Step = 0; Step <= Gen->Layout.RoomCount; ++Step) { FDungeonGridTestAccess::Step(Gen); }
			FDungeonPlacementGrid VerifiedGrid;
			VerifiedGrid.Initialize(Gen->GetActorTransform(), Gen->GridCellSize);
			const TArray<ADungeonRoomBase*> Rooms = Gen->GetRooms();
			TestTrue(TEXT("Blueprint layout advances beyond Start"), Rooms.Num() > 1);
			for (ADungeonRoomBase* Room : Rooms)
			{
				FIntPoint Cell;
				TestTrue(TEXT("Each constructed Blueprint occupies a unique grid cell"), VerifiedGrid.TryReserve(Room->GetActorTransform(), Cell));
			}
			TestEqual(TEXT("Blueprint occupancy matches committed rooms"), FDungeonGridTestAccess::Occupied(Gen), Rooms.Num());
			AddInfo(FString::Printf(TEXT("Blueprint smoke run %d: %d rooms, %d unique cells"), Run, Rooms.Num(), VerifiedGrid.Num()));
			FDungeonGridTestAccess::Clear(Gen);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridInvalidLayoutTest, "PCGDungeon.Grid.InvalidLayoutsRejected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridInvalidLayoutTest::RunTest(const FString& Parameters)
{
	FGridTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform::Identity, ADungeonTestRoom::StaticClass());
	ADungeonTestGridTerminalRoom* Defaults = GetMutableDefault<ADungeonTestGridTerminalRoom>();
	const FDungeonRoomDimensionsStruct OriginalDimensions = Defaults->RoomDimensions;
	const TArray<EDungeonRoomSideType> OriginalExits = Defaults->ExitSides;
	Gen->Layout.RoomSet->Rooms[0].RoomClass = Defaults->GetClass();
	Gen->Layout.RoomSet->Rooms[0].Weight = 0; // Picker clamps to one; validation must not skip this class.
	Defaults->RoomDimensions.Width += 1.f;
	AddExpectedError(TEXT("Grid layout:"), EAutomationExpectedErrorFlags::Contains, 2);
	Gen->RegenerateDungeon();
	TestNull(TEXT("Wrong footprint rejected even when its weight is zero"), Gen->GetStartRoom());
	TestEqual(TEXT("Preflight failure reserves no cells"), FDungeonGridTestAccess::Occupied(Gen), 0);
	Defaults->RoomDimensions = OriginalDimensions;
	Defaults->ExitSides = { EDungeonRoomSideType::Front };
	AddExpectedError(TEXT("Grid layout:"), EAutomationExpectedErrorFlags::Contains, 2);
	Gen->RegenerateDungeon();
	TestNull(TEXT("Normal room without Back entrance rejected"), Gen->GetStartRoom());
	Defaults->ExitSides = OriginalExits;
	Gen->Layout.RoomSet->Rooms[0].RoomClass = ADungeonTestRoom::StaticClass();
	Gen->Layout.FinalRooms = { Defaults->GetClass() };
	Defaults->RoomDimensions.Height += 1.f;
	AddExpectedError(TEXT("Grid layout:"), EAutomationExpectedErrorFlags::Contains, 2);
	Gen->RegenerateDungeon();
	TestNull(TEXT("Mismatched final room rejected before generation"), Gen->GetStartRoom());
	Defaults->RoomDimensions = OriginalDimensions;
	Gen->Layout.FinalRooms.Reset();
	Gen->SetActorScale3D(FVector(2, 1, 1));
	AddExpectedError(TEXT("Grid layout requires"), EAutomationExpectedErrorFlags::Contains, 1);
	Gen->RegenerateDungeon();
	TestNull(TEXT("Scaled generator rejected"), Gen->GetStartRoom());
	Gen->SetActorScale3D(FVector::OneVector);
	Gen->RegenerateDungeon();
	TestNotNull(TEXT("Restoring valid layout allows regeneration"), Gen->GetStartRoom());
	FDungeonGridTestAccess::Clear(Gen);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonGridConstructionRollbackTest, "PCGDungeon.Grid.ConstructionFailureReleasesCell",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonGridConstructionRollbackTest::RunTest(const FString& Parameters)
{
	FGridTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform::Identity, ADungeonTestRoom::StaticClass());
	if (!TestNotNull(TEXT("Start created"), Gen->GetStartRoom())) { return false; }
	UDungeonExitPointComponent* Exit = ExitOn(Gen->GetStartRoom(), EDungeonRoomSideType::Front);
	AddExpectedError(TEXT("Grid layout:"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("Grid placement:"), EAutomationExpectedErrorFlags::Contains, 1);
	TestNull(TEXT("Construction that changes dimensions is rejected"),
		FDungeonGridTestAccess::Spawn(Gen, ADungeonTestGridInvalidConstructionRoom::StaticClass(), Exit));
	TestEqual(TEXT("Failed actor leaves only Start reserved"), FDungeonGridTestAccess::Occupied(Gen), 1);
	TestNotNull(TEXT("Another room can use the released cell"),
		FDungeonGridTestAccess::Spawn(Gen, ADungeonTestRoom::StaticClass(), Exit));
	FDungeonGridTestAccess::Clear(Gen);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
