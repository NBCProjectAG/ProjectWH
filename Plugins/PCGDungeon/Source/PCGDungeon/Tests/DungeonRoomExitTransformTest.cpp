#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/DungeonTestRoom.h"
#include "Components/DungeonExitPointComponent.h"

// Regression test for the exit-rotation bug: a room's exit sockets must face AWAY from its own
// body, not into it — otherwise a room spawned at that exit grows back into the room that owns it.
// See ADungeonRoomBase::ComputeSideTransform.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonRoomExitsFaceOutwardTest, "PCGDungeon.Rooms.ExitsFaceOutward",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDungeonRoomExitsFaceOutwardTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	WorldContext.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	ADungeonTestRoom* Room = World->SpawnActor<ADungeonTestRoom>();
	Room->RoomDimensions.Depth = 500.f;
	Room->RoomDimensions.Width = 500.f;
	Room->RoomDimensions.Height = 400.f;
	Room->ExitSides = { EDungeonRoomSideType::Back, EDungeonRoomSideType::Front,
		EDungeonRoomSideType::Left, EDungeonRoomSideType::Right };
	Room->OnConstruction(Room->GetActorTransform());

	const TArray<UDungeonExitPointComponent*> Exits = Room->GetExitPoints();
	TestEqual(TEXT("Room should have one exit per requested side"), Exits.Num(), 4);

	// The room's body spans local X in [0, Depth], centered on Y and Z — its center is a stand-in
	// for "where the room's own mass is."
	const FVector RoomCenterWorld = Room->GetActorTransform().TransformPosition(
		FVector(Room->RoomDimensions.Depth * 0.5f, 0.f, Room->RoomDimensions.Height * 0.5f));

	for (UDungeonExitPointComponent* Exit : Exits)
	{
		const FVector ToCenter = (RoomCenterWorld - Exit->GetComponentLocation()).GetSafeNormal();
		const float Dot = FVector::DotProduct(Exit->GetForwardVector(), ToCenter);

		TestTrue(FString::Printf(TEXT("Exit should face away from the room body (dot=%f)"), Dot), Dot < 0.f);
	}

	WorldContext.SetCurrentWorld(nullptr);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
