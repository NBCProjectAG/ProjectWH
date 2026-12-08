#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Generation/DungeonGenerator.h"
#include "Generation/DungeonRoomSet.h"
#include "Tests/DungeonTestRoom.h"
#include "Connectors/DungeonPortal.h"
#include "Components/BoxComponent.h"

namespace
{
	struct FPortalTestWorld
	{
		UWorld* World;
		FPortalTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Editor, false);
			GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		}
		~FPortalTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	ADungeonGenerator* MakeGenerator(UWorld* World, const FTransform& Transform, UClass* PoolClass)
	{
		ADungeonGenerator* Gen = World->SpawnActor<ADungeonGenerator>(ADungeonGenerator::StaticClass(), Transform);
		Gen->Layout.StartRoomClass = ADungeonTestRoom::StaticClass();
		Gen->Layout.RoomSet = NewObject<UDungeonRoomSet>(Gen);
		FDungeonRoomPoolEntryStruct Entry;
		Entry.RoomClass = PoolClass;
		Gen->Layout.RoomSet->Rooms.Add(Entry);
		Gen->Seed = 12345;
		return Gen;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonPortalGraphTest, "PCGDungeon.PortalGraph.SeededLayersAndBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonPortalGraphTest::RunTest(const FString& Parameters)
{
	FPortalTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform::Identity, ADungeonTestRoom::StaticClass());
	Gen->Layout.IntermediateRoomCount = 5;
	Gen->Layout.MaxPortalsPerRoom = 2;
	Gen->Layout.MaxNodesPerDepth = 4;
	Gen->Layout.BranchChance = 0.f;
	Gen->Layout.ConvergeChance = 1.f;
	Gen->Layout.bForceFirstBranch = true;
	Gen->Layout.FinalRooms = { ADungeonTestPortalEndRoom::StaticClass() };
	Gen->Layout.RoomSet->Rooms[0].RoomClass = ADungeonTestPortalWideRoom::StaticClass();
	FDungeonRoomPoolEntryStruct NarrowEntry;
	NarrowEntry.RoomClass = ADungeonTestPortalNarrowRoom::StaticClass();
	Gen->Layout.RoomSet->Rooms.Add(NarrowEntry);
	TArray<TPair<int32, int32>> OriginalEdges;
	for (int32 Run = 0; Run < 2; ++Run)
	{
		Gen->RegenerateDungeon();
		const TArray<ADungeonRoomBase*> Rooms = Gen->GetRooms();
		if (!TestTrue(TEXT("Start and end generated"), Rooms.Num() >= 7)) return false;
		TestEqual(TEXT("One fixed start"), Rooms[0], Gen->GetStartRoom());
		TestEqual(TEXT("One fixed end"), Rooms.Last()->GetClass(), ADungeonTestPortalEndRoom::StaticClass());
		TMap<ADungeonRoomBase*, int32> Depths;
		Depths.Add(Rooms[0], 0);
		TMap<ADungeonRoomBase*, int32> OutDegree;
		TArray<TPair<int32, int32>> Edges;
		for (int32 Depth = 0; Depth < 6; ++Depth)
		{
			for (const FDungeonConnectionStruct& Connection : Gen->GetConnections())
			{
				if (!Depths.Contains(Connection.FromRoom.Get()) || Depths.FindRef(Connection.FromRoom.Get()) != Depth) continue;
				const int32 FromId = Rooms.IndexOfByKey(Connection.FromRoom.Get());
				const int32 ToId = Rooms.IndexOfByKey(Connection.ToRoom.Get());
				TestTrue(TEXT("Forward connection"), FromId >= 0 && ToId > FromId);
				TestEqual(TEXT("Portal target ID resolves destination"), Connection.TargetNodeId, ToId);
				TestNotNull(TEXT("Connection has portal"), Cast<ADungeonPortal>(Connection.Connector));
				Depths.Add(Connection.ToRoom.Get(), Depth + 1);
				OutDegree.FindOrAdd(Connection.FromRoom.Get())++;
				Edges.Emplace(FromId, ToId);
			}
		}
		TestEqual(TEXT("Every generated node is reachable"), Depths.Num(), Rooms.Num());
		TestEqual(TEXT("Every route has five middle rooms"), Depths.FindRef(Rooms.Last()), 6);
		TestEqual(TEXT("First intermediate layer always has two rooms"),
			OutDegree.FindRef(Rooms[0]), 2);
		int32 SecondLayerWidth = 0;
		for (const TPair<ADungeonRoomBase*, int32>& Node : Depths)
		{
			if (Node.Value == 2) ++SecondLayerWidth;
		}
		TestEqual(TEXT("Next intermediate layer converges to one room"), SecondLayerWidth, 1);
		int32 ThirdLayerWidth = 0;
		for (const TPair<ADungeonRoomBase*, int32>& Node : Depths)
		{
			if (Node.Value == 3) ++ThirdLayerWidth;
		}
		TestEqual(TEXT("One intermediate node always branches back to two"), ThirdLayerWidth, 2);
		for (int32 Depth = 0; Depth <= 6; ++Depth)
		{
			int32 Width = 0;
			TArray<ADungeonRoomBase*> SameDepth;
			for (const TPair<ADungeonRoomBase*, int32>& Node : Depths)
			{
				if (Node.Value == Depth) { ++Width; SameDepth.Add(Node.Key); }
			}
			TestTrue(TEXT("Layer width within BP limit"), Width >= 1 && Width <= 4);
			for (int32 A = 0; A < SameDepth.Num(); ++A)
			{
				for (int32 B = A + 1; B < SameDepth.Num(); ++B)
				{
					TestTrue(TEXT("Same-depth actor origins share X"), FMath::IsNearlyEqual(
						SameDepth[A]->GetActorLocation().X, SameDepth[B]->GetActorLocation().X, 0.1));
					TestFalse(TEXT("Same-depth actor origins have different Y"), FMath::IsNearlyEqual(
						SameDepth[A]->GetActorLocation().Y, SameDepth[B]->GetActorLocation().Y, 0.1));
				}
			}
		}
		for (const TPair<ADungeonRoomBase*, int32>& Degree : OutDegree)
		{
			TestTrue(TEXT("At most two portals per room"), Degree.Value <= 2);
		}
		for (int32 A = 0; A < Rooms.Num(); ++A)
		{
			for (int32 B = A + 1; B < Rooms.Num(); ++B)
			{
				TestFalse(TEXT("Authored room bounds do not overlap"),
					Rooms[A]->RoomBounds->Bounds.GetBox().Intersect(Rooms[B]->RoomBounds->Bounds.GetBox()));
				if (Depths.FindRef(Rooms[A]) < Depths.FindRef(Rooms[B]))
				{
					TestTrue(TEXT("Later depth starts beyond earlier depth's right edge"),
						Rooms[B]->RoomBounds->Bounds.GetBox().Min.X >= Rooms[A]->RoomBounds->Bounds.GetBox().Max.X + 499.9);
				}
			}
		}
		if (Run == 0) OriginalEdges = Edges;
		else
		{
			TestEqual(TEXT("Same seed produces same edge count"), Edges.Num(), OriginalEdges.Num());
			for (int32 Index = 0; Index < FMath::Min(Edges.Num(), OriginalEdges.Num()); ++Index)
			{
				TestTrue(TEXT("Same seed produces same graph"), Edges[Index] == OriginalEdges[Index]);
			}
		}
	}
	Gen->Layout.BranchChance = 1.f;
	Gen->Layout.ConvergeChance = 0.f;
	Gen->Layout.FourNodeConvergeChance = 1.f;
	Gen->RegenerateDungeon();
	TMap<ADungeonRoomBase*, int32> FourNodeDepths;
	FourNodeDepths.Add(Gen->GetStartRoom(), 0);
	for (int32 Depth = 0; Depth < 6; ++Depth)
	{
		for (const FDungeonConnectionStruct& Connection : Gen->GetConnections())
		{
			if (FourNodeDepths.Contains(Connection.FromRoom.Get())
				&& FourNodeDepths.FindRef(Connection.FromRoom.Get()) == Depth)
			{
				FourNodeDepths.Add(Connection.ToRoom.Get(), Depth + 1);
			}
		}
	}
	int32 FourNodeLayerWidth = 0;
	int32 ConvergedLayerWidth = 0;
	for (const TPair<ADungeonRoomBase*, int32>& Node : FourNodeDepths)
	{
		if (Node.Value == 3) ++FourNodeLayerWidth;
		if (Node.Value == 4) ++ConvergedLayerWidth;
	}
	TestEqual(TEXT("Layer reaches four nodes"), FourNodeLayerWidth, 4);
	TestEqual(TEXT("Four nodes converge to three"), ConvergedLayerWidth, 3);
	Gen->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonPortalRoomTest, "PCGDungeon.PortalGraph.StartOnlyAndFinalOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonPortalRoomTest::RunTest(const FString& Parameters)
{
	FPortalTestWorld Fixture;
	ADungeonGenerator* Gen = MakeGenerator(Fixture.World, FTransform::Identity, ADungeonTestRoom::StaticClass());
	Gen->Layout.RoomSet = nullptr;
	Gen->Layout.IntermediateRoomCount = 0;
	Gen->Layout.FinalRooms.Reset();
	Gen->Layout.bStartRoomOnly = true;
	Gen->RegenerateDungeon();
	TestEqual(TEXT("Start-only test layout has one room"), Gen->GetRooms().Num(), 1);
	TestEqual(TEXT("Start-only test layout has no portal"), Gen->GetConnections().Num(), 0);

	Gen->Layout.bStartRoomOnly = false;
	AddExpectedError(TEXT("Portal graph: invalid start, room set, end, or graph limits"),
		EAutomationExpectedErrorFlags::Contains, 1);
	Gen->RegenerateDungeon();
	TestEqual(TEXT("Missing final room is still rejected"), Gen->GetRooms().Num(), 0);

	Gen->Layout.FinalRooms = { ADungeonTestPortalEndRoom::StaticClass() };
	Gen->RegenerateDungeon();
	TestEqual(TEXT("Final-only layout has two rooms"), Gen->GetRooms().Num(), 2);
	TestEqual(TEXT("Final-only layout has one portal"), Gen->GetConnections().Num(), 1);
	Gen->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonPortalActivationTest, "PCGDungeon.PortalGraph.PortalAppearsOnActivation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonPortalActivationTest::RunTest(const FString& Parameters)
{
	FPortalTestWorld Fixture;
	ADungeonPortal* Portal = Fixture.World->SpawnActor<ADungeonPortal>();
	if (!TestNotNull(TEXT("Portal spawned"), Portal)) return false;
	TestTrue(TEXT("Portal starts hidden"), Portal->IsHidden());
	TestTrue(TEXT("Inactive portal cannot be entered"), Portal->TriggerVolume->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Portal->ArmDelay = 0.f; // 무장 지연 없이 바로 감지하는 경우를 검사한다
	Portal->SetActive(true);
	TestFalse(TEXT("Cleared room reveals portal"), Portal->IsHidden());
	TestTrue(TEXT("Active portal detects players"), Portal->TriggerVolume->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
	Portal->SetActive(false);
	TestTrue(TEXT("Deactivated portal hides again"), Portal->IsHidden());
	TestTrue(TEXT("Deactivated portal stops detecting players"), Portal->TriggerVolume->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Portal->Destroy();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
