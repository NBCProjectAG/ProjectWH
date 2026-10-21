#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "WHRockMazeComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Rooms/DungeonRoomBase.h"
#include "UObject/UnrealType.h"
#include "Containers/Ticker.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHRockMazePhysicsTest, "ProjectWH.RockMaze.ShellAndPassages",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHRockMazePhysicsTest::RunTest(const FString& Parameters)
{
    UClass* Original = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/BP_Cave_Cross.BP_Cave_Cross_C"));
    UClass* Maze = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Maze/BP_Cave_RockMaze.BP_Cave_RockMaze_C"));
    if (!TestNotNull(TEXT("새 바위 미로 BP"), Maze) || !TestNotNull(TEXT("원본 Cross"), Original)) return false;
    TestTrue(TEXT("Cross와 같은 C++ 기반의 복제본"), Maze->GetSuperClass() == Original->GetSuperClass());
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 Iteration = 0; Iteration < 8; ++Iteration)
    {
        const FTransform Placement(FRotator(0, Iteration % 2 ? 90.f : 0.f, 0), FVector(Iteration * 15000.f, 0, 3000.f));
        ADungeonRoomBase* Room = World->SpawnActor<ADungeonRoomBase>(Maze, Placement, Spawn);
        auto* Component = Room->FindComponentByClass<UWHRockMazeComponent>();
        if (!TestNotNull(TEXT("바위 미로 컴포넌트"), Component)) return false;
        Component->Seed = Iteration == 0 ? 1337 : Iteration;
        Component->bOverrideCeilingHeight = Iteration == 7;
        Room->DispatchBeginPlay();
        const auto& S = Component->GetLayoutState();
        if (!TestTrue(TEXT("미로 생성"), S.bReady)) return false;
        TestTrue(TEXT("모든 칸 연결"), WHMaze::IsConnected(S.Grid));
        TestEqual(TEXT("Cross 출입구 네 방향 유지"), Room->ExitSides.Num(), 4);
        TestEqual(TEXT("Cross 가로 규격 유지"), float(Room->RoomDimensions.Width), 4500.f);
        TArray<UStaticMeshComponent*> Meshes; Room->GetComponents(Meshes);
        int32 RockCount = 0; bool bFloor = false;
        for (UStaticMeshComponent* Part : Meshes)
        {
            if (Part->GetFName() == FName(TEXT("SMC_Floor"))) bFloor = Part->IsVisible();
            if (Part->ComponentHasTag(TEXT("WHCaveMazeRock")))
            {
                ++RockCount;
                TestTrue(TEXT("상자가 아닌 실제 프로젝트 바위 메시"), Part->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/")));
                TestEqual(TEXT("원본 메시 머티리얼 유지"), Part->GetNumOverrideMaterials(), 0);
            }
            if (Iteration == 7 && Part->GetFName() == FName(TEXT("SMC_WhiteWall6")))
            {
                const float Bottom = Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetComponentTransform().ToMatrixWithScale()).Min.Z;
                TestTrue(TEXT("설정한 천장 높이가 실제 천장에 적용"), FMath::IsNearlyEqual(Bottom, float(Placement.GetLocation().Z + S.FloorZ + S.CeilingHeight), 1.f));
            }
        }
        TestTrue(TEXT("기존 바닥 유지"), bFloor);
        TestEqual(TEXT("계획과 실제 바위 개수 일치"), RockCount, S.Rocks.Num());
        TestTrue(TEXT("바위 96개 상한"), RockCount > 0 && RockCount <= 96);
        TArray<UPointLightComponent*> Lights; Room->GetComponents(Lights);
        int32 CellLights = 0; for (auto* Light : Lights) if (Light->ComponentHasTag(TEXT("WHCaveMazeLight")) && Light->IsVisible()) ++CellLights;
        TestEqual(TEXT("모든 미로 칸에 조명 배치"), CellLights, S.Grid.Passages.Num());
        const auto WorldPoint = [&](FVector P) { P.Z = S.FloorZ + 100.f; return Placement.TransformPosition(P); };
        const auto Open = [&](FVector A, FVector B)
        {
            FHitResult Hit;
            const bool Blocked = World->SweepSingleByChannel(Hit, WorldPoint(A), WorldPoint(B), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f));
            if (Blocked) AddError(FString::Printf(TEXT("열린 길 충돌: seed=%d, %s (%s)->(%s)"), S.Seed, *GetNameSafe(Hit.GetComponent()), *A.ToString(), *B.ToString()));
            return !Blocked;
        };
        for (int32 Cell = 0; Cell < S.Grid.Passages.Num(); ++Cell)
            for (int32 Direction = 0; Direction < 2; ++Direction)
            {
                const int32 X = Cell % S.Grid.Columns, Y = Cell / S.Grid.Columns;
                if ((Direction == 0 && X + 1 == S.Grid.Columns) || (Direction == 1 && Y + 1 == S.Grid.Rows)) continue;
                const int32 Next = Cell + (Direction == 0 ? 1 : S.Grid.Columns);
                if (S.Grid.IsOpen(Cell, Direction)) TestTrue(TEXT("열린 모든 통로 이동 가능"), Open(S.CellCenters[Cell], S.CellCenters[Next]));
                else
                {
                    FHitResult Hit;
                    TestTrue(TEXT("막힌 경계에는 실제 충돌 벽 존재"), World->LineTraceSingleByChannel(Hit, WorldPoint(S.CellCenters[Cell]), WorldPoint(S.CellCenters[Next]), ECC_Pawn));
                }
            }
        TestTrue(TEXT("Back 진입"), Open(FVector(-50, 0, 0), S.CellCenters[S.Grid.Index(0, S.Grid.Rows / 2)]));
        TestTrue(TEXT("Front 출구"), Open(S.CellCenters[S.Grid.Index(S.Grid.Columns - 1, S.Grid.Rows / 2)], FVector(S.Depth + 50, 0, 0)));
        TestTrue(TEXT("Left 출구"), Open(S.CellCenters[S.Grid.Index(S.Grid.Columns / 2, 0)], FVector(S.Depth * 0.5f, -S.Width * 0.5f - 50, 0)));
        TestTrue(TEXT("Right 출구"), Open(S.CellCenters[S.Grid.Index(S.Grid.Columns / 2, S.Grid.Rows - 1)], FVector(S.Depth * 0.5f, S.Width * 0.5f + 50, 0)));

        // 확정 상태를 받은 쪽은 난수를 다시 사용하지 않고 같은 메시를 구성한다.
        if (Iteration == 0)
        {
            auto* Copy = World->SpawnActor<ADungeonRoomBase>(Maze, FTransform(FVector(-15000, 0, 3000)), Spawn);
            auto* Other = Copy->FindComponentByClass<UWHRockMazeComponent>();
            auto* Property = FindFProperty<FStructProperty>(UWHRockMazeComponent::StaticClass(), TEXT("State"));
            Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(Other), Property->ContainerPtrToValuePtr<void>(Component));
            Other->ProcessEvent(Other->FindFunction(TEXT("OnRep_State")), nullptr);
            TestEqual(TEXT("복제 상태 재구성"), Other->GetGeneratedRockCount(), RockCount);
            Copy->Destroy();
        }
        Room->Destroy();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHRockMazeVisualTest, "ProjectWH.RockMaze.VisualControls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHRockMazeVisualTest::RunTest(const FString& Parameters)
{
    UClass* Maze = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Maze/BP_Cave_RockMaze.BP_Cave_RockMaze_C"));
    if (!TestNotNull(TEXT("바위 미로 BP"), Maze)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Create = [&]()
    {
        auto* Room = World->SpawnActor<ADungeonRoomBase>(Maze, FTransform::Identity, Spawn);
        auto* Component = Room->FindComponentByClass<UWHRockMazeComponent>();
        Component->Seed = 1337;
        Component->WallVisualSettings = FWHMazeRockVisualSettingsStruct();
        Component->JointVisualSettings = FWHMazeRockVisualSettingsStruct();
        Component->MeshVisualOverrides.Reset();
        return Room;
    };
    auto* BaseRoom = Create(); BaseRoom->DispatchBeginPlay();
    const auto Base = BaseRoom->FindComponentByClass<UWHRockMazeComponent>()->GetLayoutState();
    if (!TestTrue(TEXT("기준 미로 생성"), Base.bReady && !Base.Rocks.IsEmpty())) return false;
    BaseRoom->Destroy();
    for (int32 Mode = 0; Mode < 5; ++Mode)
    {
        auto* Room = Create(); auto* Component = Room->FindComponentByClass<UWHRockMazeComponent>();
        FWHMazeRockVisualSettingsStruct Visual;
        if (Mode == 0) Visual.ScaleMultiplier = FVector(0.8, 0.9, 0.65);
        if (Mode == 1) { Visual.RotationOffset = FRotator(12, 20, 5); Visual.Offset = FVector(10, 20, 30); }
        if (Mode == 2) Visual.Sizing = EWHMazeRockSizingType::KeepProportions;
        if (Mode == 3) Visual.Sizing = EWHMazeRockSizingType::OriginalMeshSize;
        Component->WallVisualSettings = Visual; Component->JointVisualSettings = Visual;
        if (Mode == 4)
        {
            FWHMazeRockMeshOverrideStruct Override;
            Override.Mesh = Base.Rocks[0].Mesh; Override.ScaleMultiplier = FVector(0.7, 0.8, 0.9);
            Component->MeshVisualOverrides.Add(Override);
        }
        Room->DispatchBeginPlay();
        const auto& State = Component->GetLayoutState();
        if (!TestTrue(TEXT("외형 설정 적용 후 생성"), State.bReady)) return false;
        TestTrue(TEXT("외형 조정이 길 구조를 바꾸지 않음"), State.Grid.Passages == Base.Grid.Passages);
        TestEqual(TEXT("외형 조정으로 바위가 추가되지 않음"), State.Rocks.Num(), Base.Rocks.Num());
        TestEqual(TEXT("충돌 개수 유지"), State.Solids.Num(), Base.Solids.Num());
        for (int32 I = 0; I < State.Solids.Num(); ++I)
            TestTrue(TEXT("충돌 치수와 위치 유지"), State.Solids[I].Equals(Base.Solids[I]));
        for (int32 I = 0; I < State.Rocks.Num(); ++I)
        {
            const auto& Rock = State.Rocks[I]; const auto& Before = Base.Rocks[I];
            TestTrue(TEXT("메시 선택 유지"), Rock.Mesh == Before.Mesh);
            FVector Expected = Before.Transform.GetScale3D();
            if (Mode == 0) Expected *= Visual.ScaleMultiplier;
            if (Mode == 2) Expected = FVector(Expected.GetMin());
            if (Mode == 3) Expected = FVector::OneVector;
            if (Mode == 4 && Rock.Mesh == Base.Rocks[0].Mesh) Expected *= FVector(0.7, 0.8, 0.9);
            TestTrue(TEXT("외형 크기 설정 반영"), Rock.Transform.GetScale3D().Equals(Expected, 0.001));
            const auto Box = Rock.Mesh->GetBoundingBox();
            const double Bottom = Box.TransformBy(Rock.Transform.ToMatrixWithScale()).Min.Z;
            const double BaseBottom = Box.TransformBy(Before.Transform.ToMatrixWithScale()).Min.Z;
            TestTrue(TEXT("크기·회전 변경 시 바닥 기준 유지"), FMath::IsNearlyEqual(Bottom, BaseBottom + (Mode == 1 ? 30.0 : 0.0), 0.01));
        }
        if (Mode == 1)
            TestFalse(TEXT("회전 보정 적용"), State.Rocks[0].Transform.GetRotation().Equals(Base.Rocks[0].Transform.GetRotation()));
        Room->Destroy();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHRockMazePreviewTest, "ProjectWH.RockMaze.BlueprintPreviewRefresh",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHRockMazePreviewTest::RunTest(const FString& Parameters)
{
    UClass* Maze = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Maze/BP_Cave_RockMaze.BP_Cave_RockMaze_C"));
    if (!TestNotNull(TEXT("바위 미로 BP"), Maze)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
    GEngine->CreateNewWorldContext(EWorldType::EditorPreview).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Room = World->SpawnActor<ADungeonRoomBase>(Maze, FTransform::Identity, Spawn);
    auto* Component = Room->FindComponentByClass<UWHRockMazeComponent>();
    if (!TestTrue(TEXT("등록 시 초기 배치 생성"), Component && Component->GetLayoutState().bReady)) return false;
    const auto AtRegistration = Component->GetLayoutState();
    const auto InitialVisual = Component->WallVisualSettings;
    // BP 재구성은 OnRegister 뒤에 인스턴스 속성을 복원할 수 있다.
    Component->WallVisualSettings.ScaleMultiplier.Z *= 0.75;
    FTSTicker::GetCoreTicker().Tick(0.016f);
    int32 RestoredChanges = 0;
    for (int32 I = 0; I < AtRegistration.Rocks.Num(); ++I)
        if (!AtRegistration.Rocks[I].Transform.GetScale3D().Equals(Component->GetLayoutState().Rocks[I].Transform.GetScale3D())) ++RestoredChanges;
    TestTrue(TEXT("OnRegister 후 복원한 외형 설정도 미리보기에 반영됨"), RestoredChanges > 0);
    Component->WallVisualSettings = InitialVisual;
    Component->RebuildPreview();
    if (!TestTrue(TEXT("BP 미리보기 초기 생성"), Component && Component->GetLayoutState().bReady)) return false;
    const auto Before = Component->GetLayoutState();
    auto* Template = Cast<UWHRockMazeComponent>(Component->GetArchetype());
    if (!TestTrue(TEXT("SCS 템플릿 존재"), Template && Template->IsTemplate())) return false;
    const auto OriginalVisual = Template->WallVisualSettings;
    ON_SCOPE_EXIT { Template->WallVisualSettings = OriginalVisual; };

    auto* Member = FindFProperty<FStructProperty>(UWHRockMazeComponent::StaticClass(), TEXT("WallVisualSettings"));
    auto* Scale = FindFProperty<FStructProperty>(FWHMazeRockVisualSettingsStruct::StaticStruct(), TEXT("ScaleMultiplier"));
    auto* Axis = FindFProperty<FProperty>(Scale->Struct, TEXT("Z"));
    FEditPropertyChain Chain; Chain.AddTail(Member); Chain.AddTail(Scale); Chain.AddTail(Axis);
    Chain.SetActiveMemberPropertyNode(Member); Chain.SetActivePropertyNode(Axis);
    // Property Editor가 템플릿과 미리보기 인스턴스에 값을 전파한 뒤 보내는 중첩 속성 알림.
    Template->WallVisualSettings.ScaleMultiplier.Z *= 0.5;
    Component->WallVisualSettings = Template->WallVisualSettings;
    FPropertyChangedEvent Event(Axis, EPropertyChangeType::ValueSet); Event.SetActiveMemberProperty(Member);
    FPropertyChangedChainEvent ChainEvent(Chain, Event);
    Template->PostEditChangeChainProperty(ChainEvent);
    FTSTicker::GetCoreTicker().Tick(0.016f);
    Component = Room->FindComponentByClass<UWHRockMazeComponent>();
    if (!TestNotNull(TEXT("편집 후 미리보기 컴포넌트"), Component)) return false;
    const auto& After = Component->GetLayoutState();
    TestEqual(TEXT("편집해도 메시가 중복 생성되지 않음"), After.Rocks.Num(), Before.Rocks.Num());
    int32 Changed = 0;
    for (int32 I = 0; I < FMath::Min(After.Rocks.Num(), Before.Rocks.Num()); ++I)
        if (!After.Rocks[I].Transform.GetScale3D().Equals(Before.Rocks[I].Transform.GetScale3D())) ++Changed;
    TestTrue(TEXT("BP 템플릿의 중첩 Visual 변경이 Viewport에 반영됨"), Changed > 0);
    TArray<UStaticMeshComponent*> Meshes; Room->GetComponents(Meshes);
    int32 Count = 0;
    for (auto* Part : Meshes) if (Part->ComponentHasTag(TEXT("WHCaveMazeRock"))) ++Count;
    TestEqual(TEXT("Viewport의 실제 바위 수도 유지"), Count, After.Rocks.Num());
    Room->Destroy();
    return true;
}
#endif
