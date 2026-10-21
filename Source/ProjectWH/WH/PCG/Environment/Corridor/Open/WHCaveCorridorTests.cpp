#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "WHCaveCorridorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Rooms/DungeonRoomBase.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHOpenCorridorLayoutTest, "ProjectWH.OpenCorridor.Layout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHOpenCorridorLayoutTest::RunTest(const FString& Parameters)
{
    FWHCaveCorridorSettingsStruct P;
    P.Meshes = {
        LoadObject<UStaticMesh>(nullptr, TEXT("/Game/SoulCave/Environment/Meshes/Rocks/SM_Cave_Rock_CurvedWall.SM_Cave_Rock_CurvedWall")),
        LoadObject<UStaticMesh>(nullptr, TEXT("/Game/SoulCave/Environment/Meshes/Rocks/SM_Cave_Rock_Large02.SM_Cave_Rock_Large02")),
        LoadObject<UStaticMesh>(nullptr, TEXT("/Game/SoulCave/Environment/Meshes/Rocks/SM_Cave_Rock_Medium02.SM_Cave_Rock_Medium02"))};
    P.WallMeshes={LoadObject<UStaticMesh>(nullptr,TEXT("/Game/SoulCave/Environment/Meshes/Rocks/SM_Cave_Rock_Large02.SM_Cave_Rock_Large02")),
        LoadObject<UStaticMesh>(nullptr,TEXT("/Game/SoulCave/Environment/Meshes/Rocks/SM_Cave_Rock_Medium02.SM_Cave_Rock_Medium02"))};
    for (int32 Mode = 1; Mode <= 2; ++Mode)
        for (int32 Seed = 0; Seed < 64; ++Seed)
        {
            P.Style = EWHCaveCorridorStyleType(Mode);
            FWHCaveCorridorStateStruct A, B; FString Reason;
            if (!TestTrue(TEXT("소수의 큰 바위 자동 배치"), WHCaveCorridor::Generate(A, P, Seed, Reason))) { AddError(Reason); return false; }
            WHCaveCorridor::Generate(B, P, Seed, Reason);
            TestTrue(TEXT("같은 시드의 배치 재현"), A.Cells == B.Cells);
            TestTrue(TEXT("4개 문 연결"), WHCaveCorridor::AllDoorsConnected(A));
            TestEqual(TEXT("주 동선과 좌우 출구 경로"), A.Paths.Num(), 3);
            FWHCaveCorridorStateStruct MainOnly; MainOnly.Paths.Add(A.Paths[0]);
            for(int32 Branch=1;Branch<3;++Branch)
                TestTrue(TEXT("좌우 출구는 주 복도 중간에서 연결"), WHCaveCorridor::DistanceToRoutes(MainOnly,A.Paths[Branch].Points[0])<0.1f);
            double Backtrack = 0;
            for (int32 Index = 1; Index < A.Paths[0].Points.Num(); ++Index)
                Backtrack += FMath::Max(0.0, A.Paths[0].Points[Index - 1].X - A.Paths[0].Points[Index].X);
            TestTrue(TEXT("주 동선은 큰 U턴 없이 출구 방향으로 진행"), Backtrack <= P.PassageWidth);
            TestTrue(TEXT("내부 바위 수 상한"), A.Rocks.Num() >= 4 && A.Rocks.Num() <= P.MaxRockCount);
            for (int32 Index = 0; Index < A.Rocks.Num(); ++Index)
            {
                const auto& Rock = A.Rocks[Index];
                TestTrue(TEXT("시드별 실제 메시 트랜스폼 재현"), Rock.Transform.Equals(B.Rocks[Index].Transform));
                const FVector Scale = Rock.Transform.GetScale3D();
                TestTrue(TEXT("한 축으로 늘리지 않는 균일 스케일"), FMath::IsNearlyEqual(Scale.X,Scale.Y) && FMath::IsNearlyEqual(Scale.Y,Scale.Z));
                TestTrue(TEXT("실제 메시 경계까지 최소 통로 폭 확보"), WHCaveCorridor::HasRockClearance(A,Rock,P.PassageWidth*0.5f+29.f));
            }
            int32 Empty = 0; for (uint8 Cell : A.Cells) if (!Cell) ++Empty;
            TestTrue(TEXT("동선 밖에도 열린 바닥 유지"), Empty > A.Cells.Num() * 0.25f);
        }
    FWHCaveCorridorStateStruct OnlyBoulders; FString Reason;
    P.MaxRockCount = 33;
    TestFalse(TEXT("32개를 넘는 설정을 명시적으로 거부"), WHCaveCorridor::Generate(OnlyBoulders, P, 1337, Reason));
    P.MaxRockCount = 20;
    P.PassageWidth = 5000;
    TestFalse(TEXT("공간 부족 설정을 명시적으로 거부"), WHCaveCorridor::Generate(OnlyBoulders, P, 1, Reason));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHOpenCorridorPhysicsTest, "ProjectWH.OpenCorridor.ChildAndPhysics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHOpenCorridorPhysicsTest::RunTest(const FString& Parameters)
{
    UClass* Parent = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/BP_Cave_Cross.BP_Cave_Cross_C"));
    UClass* Child = LoadClass<ADungeonRoomBase>(nullptr, TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Cave/Corridor/BP_Cave_CorridorCross.BP_Cave_CorridorCross_C"));
    // 복제본이어야 한다. BP_Cave_Cross를 상속하면 원본 수정이 복도방에 따라 들어온다.
    if (!TestNotNull(TEXT("복도방 BP"), Child) || !TestNotNull(TEXT("BP_Cave_Cross"), Parent)) return false;
    if (!TestFalse(TEXT("BP_Cave_Cross의 자식이 아닌 복제본"), Child->IsChildOf(Parent))) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 Iteration = 0; Iteration < 6; ++Iteration)
    {
        const FTransform Placement(FRotator(0, Iteration % 2 ? 90 : 0, 0), FVector(Iteration * 12000, 0, 0));
        ADungeonRoomBase* Room = World->SpawnActor<ADungeonRoomBase>(Child, Placement, Spawn);
        UWHCaveCorridorComponent* C = Room->FindComponentByClass<UWHCaveCorridorComponent>();
        if (!TestNotNull(TEXT("내부 전용 컴포넌트"), C)) return false;
        C->Seed = Iteration == 0 ? 1337 : Iteration;
        C->LayoutStyle = EWHCaveCorridorStyleType(Iteration % 2 + 1);
        Room->DispatchBeginPlay();
        const auto& S = C->GetLayoutState();
        if (!TestTrue(TEXT("배치 생성"), S.bReady)) return false;
        TestEqual(TEXT("4개 출입구 상속"), Room->ExitSides.Num(), 4);
        TArray<UStaticMeshComponent*> Parts; Room->GetComponents(Parts);
        for (UStaticMeshComponent* Part : Parts)
        {
            if (Part->GetFName() == FName(TEXT("SMC_Floor"))) TestTrue(TEXT("기존 바닥 유지"), Part->IsVisible());
        }
        int32 Visual = 0;
        for (UStaticMeshComponent* Part : Parts)
            if (Part->ComponentHasTag(TEXT("WHCaveCorridorGenerated")))
            {
                ++Visual;
                TestFalse(TEXT("작은 메시 인스턴스 채우기 제거"), Part->IsA<UInstancedStaticMeshComponent>());
                TestTrue(TEXT("바위 자체의 충돌 사용"), Part->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
            }
        TestEqual(TEXT("생성 계획과 실제 메시 수 일치"), Visual, S.Rocks.Num());
        TestTrue(FString::Printf(TEXT("큰 내부 메시 상한 (%d개)"), Visual), Visual >= 4 && Visual <= C->MaxRockCount && Visual <= 32);
        const auto Check = [&](FVector A, FVector B, const TCHAR* Label)
        {
            A.Z = B.Z = S.FloorZ + 100.f;
            FHitResult Hit;
            const bool bHit = World->SweepSingleByChannel(Hit, Placement.TransformPosition(A), Placement.TransformPosition(B),
                FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f));
            if (bHit) AddError(FString::Printf(TEXT("%s: %s, local=(%.0f,%.0f)->(%.0f,%.0f)"), Label,
                *GetNameSafe(Hit.GetComponent()), A.X, A.Y, B.X, B.Y));
            return !bHit;
        };
        for (const auto& Path : S.Paths)
            for (int32 Index = 1; Index < Path.Points.Num(); ++Index)
                if (!Check(Path.Points[Index - 1], Path.Points[Index], TEXT("확보 동선"))) return false;
        TestTrue(TEXT("입구 통과"), Check(FVector(-150,0,0), FVector(550,0,0), TEXT("Back 문")));
        TestTrue(TEXT("정면 출구 통과"), Check(FVector(S.Depth-550,0,0), FVector(S.Depth+150,0,0), TEXT("Front 문")));
        TestTrue(TEXT("좌측 출구 통과"), Check(FVector(S.Depth/2,-S.Width/2+550,0), FVector(S.Depth/2,-S.Width/2-150,0), TEXT("Left 문")));
        TestTrue(TEXT("우측 출구 통과"), Check(FVector(S.Depth/2,S.Width/2-550,0), FVector(S.Depth/2,S.Width/2+150,0), TEXT("Right 문")));
        // 클라이언트가 배치 데이터를 받은 뒤 생성하는 경로와 부품이 같은지 확인한다. 실제 네트워크 세션은 별도다.
        ADungeonRoomBase* Receiver = World->SpawnActor<ADungeonRoomBase>(Child, FTransform(FVector(0,15000,0)), Spawn);
        auto* R = Receiver->FindComponentByClass<UWHCaveCorridorComponent>();
        auto* Property = FindFProperty<FStructProperty>(UWHCaveCorridorComponent::StaticClass(), TEXT("State"));
        Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(R), Property->ContainerPtrToValuePtr<void>(C));
        R->ProcessEvent(R->FindFunctionChecked(TEXT("OnRep_State")), nullptr);
        TestTrue(TEXT("확정된 배치 상태 재구성"), R->GetLayoutState().Cells == S.Cells);
        Receiver->Destroy(); Room->Destroy();
    }
    return true;
}
#endif
