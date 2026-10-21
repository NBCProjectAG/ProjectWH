#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WHMazeRoom.h"
#include "WHMazeKitDataAsset.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMazeKitCollisionTest, "ProjectWH.Maze.ModularKitCollision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMazeKitCollisionTest::RunTest(const FString& Parameters)
{
    UClass* RoomClass = LoadClass<AWHMazeRoom>(nullptr,
        TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Maze/BP_Cave_MazeRoom.BP_Cave_MazeRoom_C"));
    if (!TestNotNull(TEXT("미로 BP"), RoomClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    World->InitializeActorsForPlay(FURL());
    const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 88.f);
    const auto Blocked = [&](FVector Start, FVector End)
    {
        return World->SweepTestByChannel(Start, End, FQuat::Identity, ECC_Pawn, Capsule);
    };
    for (int32 Iteration = 0; Iteration < 6; ++Iteration)
    {
        const FTransform Placement(FRotator(0, Iteration % 2 ? 90.f : 0.f, 0), FVector(Iteration * 10000.f, 0, 0));
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AWHMazeRoom* Room = World->SpawnActor<AWHMazeRoom>(RoomClass, Placement, Spawn);
        if (!TestNotNull(TEXT("생성된 미로"), Room)) return false;
        Room->ExitSides = {EDungeonRoomSideType::Back, EDungeonRoomSideType::Front,
            EDungeonRoomSideType::Left, EDungeonRoomSideType::Right};
        Room->DispatchBeginPlay();
        const FWHMazeGridStruct& Grid = Room->GetMazeGrid();
        if (!TestTrue(TEXT("미로 연결"), WHMaze::IsConnected(Grid))) return false;
        for (int32 Y = 0; Y < Grid.Rows; ++Y)
        {
            for (int32 X = 0; X < Grid.Columns; ++X)
            {
                for (int32 Direction = 0; Direction < 2; ++Direction)
                {
                    const int32 NextX = X + (Direction == 0 ? 1 : 0);
                    const int32 NextY = Y + (Direction == 1 ? 1 : 0);
                    if (NextX >= Grid.Columns || NextY >= Grid.Rows) continue;
                    const bool bHit = Blocked(Room->GetCellWorldLocation(X, Y) + FVector(0, 0, 100),
                        Room->GetCellWorldLocation(NextX, NextY) + FVector(0, 0, 100));
                    TestEqual(TEXT("통로 그래프와 실제 캡슐 충돌 일치"), bHit, !Grid.IsOpen(Grid.Index(X, Y), Direction));
                }
            }
        }
        const FVector Outside[] = { FVector(-100, 0, 100), FVector(4600, 0, 100),
            FVector(2250, -2350, 100), FVector(2250, 2350, 100) };
        const FIntPoint Inside[] = { {0, 4}, {8, 4}, {4, 0}, {4, 8} };
        for (int32 Door = 0; Door < 4; ++Door)
            TestFalse(TEXT("네 방향 출입구 통과"), Blocked(Placement.TransformPosition(Outside[Door]),
                Room->GetCellWorldLocation(Inside[Door].X, Inside[Door].Y) + FVector(0, 0, 100)));

        TArray<UInstancedStaticMeshComponent*> Components;
        Room->GetComponents(Components);
        TArray<FBox> CollisionBoxes;
        for (UInstancedStaticMeshComponent* Component : Components)
        {
            for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index)
            {
                FTransform Transform;
                Component->GetInstanceTransform(Index, Transform);
                if (Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
                    TestTrue(TEXT("외형 메시 크기 유지"), Transform.GetScale3D().Equals(FVector::OneVector));
                else
                    CollisionBoxes.Add(FBox(FVector(-50), FVector(50)).TransformBy(Transform));
            }
        }
        for (int32 A = 0; A < CollisionBoxes.Num(); ++A)
        {
            const FBox& Box = CollisionBoxes[A];
            TestTrue(TEXT("벽이 방 내부에 있음"), Box.Min.X >= -0.01 && Box.Max.X <= 4500.01
                && Box.Min.Y >= -2250.01 && Box.Max.Y <= 2250.01);
            for (int32 B = A + 1; B < CollisionBoxes.Num(); ++B)
            {
                const FVector Overlap = Box.Max.ComponentMin(CollisionBoxes[B].Max)
                    - Box.Min.ComponentMax(CollisionBoxes[B].Min);
                TestFalse(TEXT("기둥과 벽의 부피 중복 없음"), Overlap.X > 0.01 && Overlap.Y > 0.01 && Overlap.Z > 0.01);
            }
        }
        Room->Destroy();
    }
    UWHMazeKitDataAsset* InvalidKit = NewObject<UWHMazeKitDataAsset>();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    InvalidKit->Posts = {Cube};
    FString Reason;
    TestFalse(TEXT("잘못된 크기의 메시 거부"), InvalidKit->ValidateKit(Reason));
    TestFalse(TEXT("규격 오류 설명 제공"), Reason.IsEmpty());
    return true;
}

#endif
