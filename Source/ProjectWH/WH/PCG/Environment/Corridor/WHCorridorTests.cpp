#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WHCorridorRoom.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"
#include "WH/PCG/WHRoomSpotComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHCorridorLayoutTest, "ProjectWH.Corridor.LayoutAndSettings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHCorridorLayoutTest::RunTest(const FString& Parameters)
{
    FWHCorridorSettingsStruct Settings;
    TSet<uint32> DifferentLayouts;
    for (int32 Seed = 0; Seed < 48; ++Seed)
    {
        FWHCorridorStateStruct A, B;
        FString Reason;
        if (!TestTrue(*Reason, WHCorridor::Generate(A, Settings, Seed, Reason))) return false;
        TestTrue(TEXT("같은 시드 재생성"), WHCorridor::Generate(B, Settings, Seed, Reason));
        TestEqual(TEXT("동선 양옆에 비대칭 암벽 덩어리"), A.Walls.Num(), Settings.DividerCount * 2 + 1);
        uint32 Hash = 0;
        for (int32 Wall = 0; Wall < A.Walls.Num(); ++Wall)
        {
            TestTrue(TEXT("같은 시드의 곡선 일치"), A.Walls[Wall].Points == B.Walls[Wall].Points);
            for (const FVector& Point : A.Walls[Wall].Points) Hash = HashCombine(Hash, GetTypeHash(Point));
        }
        DifferentLayouts.Add(Hash);
        const TArray<FVector>& Path = A.Paths[0].Points;
        double Length = 0;
        for (int32 Index = 1; Index < Path.Num(); ++Index)
        {
            Length += FVector::Distance(Path[Index - 1], Path[Index]);
            TestTrue(TEXT("출구 방향으로 항상 전진하고 왕복하지 않음"), Path[Index].X > Path[Index - 1].X);
            TestTrue(TEXT("주 동선 최소 폭"), WHCorridor::HasWallClearance(A, Path[Index - 1], Path[Index], Settings.PassageWidth * 0.5f));
        }
        TestTrue(TEXT("완만한 굽이로 직선보다 긴 복도"), Length > Settings.Depth * 1.1 && Length < Settings.Depth * 2.0);
        for (const FWHCorridorWallStruct& Wall : A.Walls)
        {
            TestEqual(TEXT("끝과 몸통 폭을 개별 보관"), Wall.HalfWidths.Num(), Wall.Points.Num());
            for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
                TestTrue(TEXT("칸막이가 아닌 전진 방향 암벽"), Wall.Points[Index].X > Wall.Points[Index - 1].X);
        }
    }
    TestTrue(TEXT("시드마다 배치 변경"), DifferentLayouts.Num() > 40);
    Settings.DividerCount = 6;
    Settings.Depth = 10000.f;
    Settings.PassageWidth = 300.f;
    Settings.CurveBend = 0.f;
    Settings.DiagonalSlant = 0.f;
    FWHCorridorStateStruct MoreBends;
    FString Reason;
    TestTrue(TEXT("3개를 넘는 6개 굽이 지원"), WHCorridor::Generate(MoreBends, Settings, 100, Reason));
    TestEqual(TEXT("굽이를 임의로 줄이지 않음"), MoreBends.Walls.Num(), 13);
    Settings.PassageWidth = 4000.f;
    TestFalse(TEXT("공간 부족 설정 거부"), WHCorridor::Generate(MoreBends, Settings, 100, Reason));
    TestFalse(TEXT("설정 오류 이유 제공"), Reason.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHCorridorPhysicalTest, "ProjectWH.Corridor.PhysicalPathsAndSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHCorridorPhysicalTest::RunTest(const FString& Parameters)
{
    UClass* RoomClass = LoadClass<AWHCorridorRoom>(nullptr,
        TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Corridor/BP_Cave_CorridorRoom.BP_Cave_CorridorRoom_C"));
    if (!TestNotNull(TEXT("새 복도방 BP"), RoomClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    FStructProperty* StateProperty = FindFProperty<FStructProperty>(AWHCorridorRoom::StaticClass(), TEXT("CorridorState"));
    for (int32 Iteration = 0; Iteration < 8; ++Iteration)
    {
        const FTransform Placement(FRotator(0, Iteration % 2 ? 90.f : 0.f, 0), FVector(Iteration * 12000.f, 0, 0));
        AWHCorridorRoom* Room = World->SpawnActor<AWHCorridorRoom>(RoomClass, Placement, Spawn);
        if (!TestNotNull(TEXT("생성된 복도"), Room)) return false;
        if (Iteration >= 4) Room->ExitSides = {EDungeonRoomSideType::Back, EDungeonRoomSideType::Front, EDungeonRoomSideType::Left, EDungeonRoomSideType::Right};
        Room->DispatchBeginPlay();
        const FWHCorridorStateStruct& State = Room->GetCorridorState();
        if (!TestTrue(TEXT("유효한 복도"), State.bReady)) return false;
        TestFalse(TEXT("입구에서 출구까지 바로 통과 불가"), WHCorridor::HasWallClearance(State,
            FVector(200, 0, 0), FVector(State.Depth - 200, 0, 0), 34.f));
        const auto Blocked = [&](FVector A, FVector B, FCollisionShape Shape, float Height)
        {
            return World->SweepTestByChannel(Placement.TransformPosition(A + FVector(0, 0, Height)),
                Placement.TransformPosition(B + FVector(0, 0, Height)), FQuat::Identity, ECC_Pawn, Shape);
        };
        for (const FWHCorridorPathStruct& Path : State.Paths)
        {
            for (int32 Index = 1; Index < Path.Points.Num(); ++Index)
            {
                const FVector A = Path.Points[Index - 1], B = Path.Points[Index];
                TestFalse(TEXT("캡슐로 복도 전체 통과"), Blocked(A, B, FCollisionShape::MakeCapsule(34.f, 88.f), 100.f));
                const float Margin = State.OuterThickness + State.PassageWidth * 0.5f + 1.f;
                if (A.X > Margin && B.X > Margin && A.X < State.Depth - Margin && B.X < State.Depth - Margin
                    && FMath::Abs(A.Y) < State.Width * 0.5f - Margin && FMath::Abs(B.Y) < State.Width * 0.5f - Margin)
                    TestFalse(TEXT("내부 통로 폭 실제 충돌 검사"), Blocked(A, B, FCollisionShape::MakeSphere(State.PassageWidth * 0.5f - 1.f), 450.f));
            }
        }
        for (UWHRoomSpotComponent* Spot : UWHRoomSpotComponent::FindSpots(Room, EWHRoomSpotType::PlayerSpot))
        {
            const FVector P = Spot->GetComponentLocation() + FVector(0, 0, 100);
            TestFalse(TEXT("플레이어 시작 위치 여유"), World->SweepTestByChannel(P, P + FVector(0, 0, 0.1f), FQuat::Identity,
                ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f)));
        }
        // 이미 확정된 상태만 받아도 동일한 부품이 구성되는지 검사한다. 실제 네트워크 세션 검사는 별도다.
        AWHCorridorRoom* Receiver = World->SpawnActor<AWHCorridorRoom>(RoomClass, FTransform(FVector(0, 15000, 0)), Spawn);
        StateProperty->CopyCompleteValue(StateProperty->ContainerPtrToValuePtr<void>(Receiver), StateProperty->ContainerPtrToValuePtr<void>(Room));
        Receiver->ProcessEvent(Receiver->FindFunctionChecked(TEXT("OnRep_CorridorState")), nullptr);
        TArray<UInstancedStaticMeshComponent*> Original, Received;
        Room->GetComponents(Original);
        Receiver->GetComponents(Received);
        int32 OriginalCount = 0, ReceivedCount = 0;
        for (UInstancedStaticMeshComponent* Component : Original) OriginalCount += Component->GetInstanceCount();
        for (UInstancedStaticMeshComponent* Component : Received) ReceivedCount += Component->GetInstanceCount();
        TestEqual(TEXT("확정 상태의 부품 수 일치"), ReceivedCount, OriginalCount);
        TestTrue(TEXT("확정 상태의 경로 일치"), Receiver->GetCorridorState().Paths[0].Points == State.Paths[0].Points);
        Receiver->Destroy();
        Room->Destroy();
    }
    return true;
}

#endif
