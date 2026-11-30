#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/WHChampionRoomLinkComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/PCG/Environment/Rockfall/WHRockfallComponent.h"
#include "UObject/UnrealType.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/Phases/WHRoomPhaseComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionRoomRockfallTest,
    "ProjectWH.Monster.Boss.RoomRockfall", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionRoomRockfallTest::RunTest(const FString& Parameters)
{
    UClass* Class=LoadClass<AActor>(nullptr,TEXT("/Game/WH/Maps/Dungeon/Blueprints/Rooms/Boss/BP_Cave_Boss.BP_Cave_Boss_C"));
    if(!TestNotNull(TEXT("실제 보스방 BP"),Class)) return false;
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Owner=World->SpawnActor<AActor>(Class,FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
    auto* Room=Owner->FindComponentByClass<UWHRoomComponent>();
    auto* Phase=Owner->FindComponentByClass<UWHRoomPhaseComponent>();
    auto* Link=Owner->FindComponentByClass<UWHChampionRoomLinkComponent>();
    if(!Room || !Phase || !TestNotNull(TEXT("방 연결 컴포넌트"),Link)) return false;
    TestTrue(TEXT("파괴형 낙석 연결 저장됨"),Link->bUseDestructibleRockfall);
    auto* Spawner=Owner->FindComponentByClass<UWHRockfallComponent>();
    if (!TestNotNull(TEXT("낙석 생성기"),Spawner)) return false;
    TestEqual(TEXT("한 회차 7개 설정"),FindFProperty<FIntProperty>(Spawner->GetClass(),TEXT("RocksPerBatch"))->GetPropertyValue_InContainer(Spawner),7);
    TestEqual(TEXT("동시 최대 12개 설정"),FindFProperty<FIntProperty>(Spawner->GetClass(),TEXT("MaxTotalRocks"))->GetPropertyValue_InContainer(Spawner),12);
    TestTrue(TEXT("기존 낙석 위 착지 허용"),FindFProperty<FBoolProperty>(Spawner->GetClass(),TEXT("bAllowLandingOnExistingRocks"))->GetPropertyValue_InContainer(Spawner));
    Room->InitRoom({}); Room->ConfigureManualClearRule();
    // 전투 AI를 돌리지 않고 실제 방과 바닥, 생성 영역, 낙석 BP를 그대로 검증한다.
    auto* Boss=World->SpawnActor<AActor>(Spawn);
    auto* Combat=NewObject<UWHChampionCombatComponent>(Boss);
    Boss->AddInstanceComponent(Combat); Combat->RegisterComponent();
    World->InitializeActorsForPlay(FURL()); World->bShouldSimulatePhysics=true; World->BeginPlay();
    Owner->DispatchBeginPlay(); Boss->DispatchBeginPlay(); World->SetBegunPlay(true);
    Room->StartRoom(); Room->RegisterRoomMonster(Boss);
    int32 Peak=0; TSet<FName> Seen; bool bFalling=false; bool bLanded=false;
    auto Observe=[&]() {
        int32 LiveCount=0;
        for(TActorIterator<AWHBossFallingRock> It(World);It;++It)
        {
            ++LiveCount; Seen.Add(It->GetFName());
            bFalling |= It->GetRockState()==EWHRockfallStateType::Falling;
            bLanded |= It->GetRockState()==EWHRockfallStateType::Solid || It->GetRockState()==EWHRockfallStateType::Landed;
        }
        Peak=FMath::Max(Peak,LiveCount);
    };
    auto Advance=[&](float Seconds) {
        for(int32 I=0;I<FMath::CeilToInt(Seconds*60);++I) { ++GFrameCounter; World->Tick(LEVELTICK_All,1.f/60); Observe(); }
    };
    Advance(.3f); TestEqual(TEXT("1페이즈 낙석 없음"),Seen.Num(),0);
    Combat->OnPhaseTwoRoarStarted.Broadcast(); Observe();
    TestEqual(TEXT("대포효로 방 2페이즈"),Phase->GetCurrentPhase(),EWHRoomPhaseType::Phase2);
    const int32 First=Seen.Num(); TestEqual(TEXT("2페이즈 첫 낙석 7개 실제 생성"),First,7);
    Advance(Link->DestructibleRockfallInterval+1.f);
    TestTrue(TEXT("다음 회차 낙석 실제 추가 생성"),Seen.Num()>First);
    TestTrue(TEXT("생성된 낙석이 낙하 상태로 진행"),bFalling);
    TestTrue(TEXT("지형형 낙석이 바닥에 착지"),bLanded);
    TestTrue(TEXT("생성 중에도 최대 12개 유지"),Peak<=12);
    Room->ClearRoom(); const int32 BeforeStop=Seen.Num();
    Advance(Link->DestructibleRockfallInterval+1.f);
    TestEqual(TEXT("방 클리어 후 새 낙석 없음"),Seen.Num(),BeforeStop);
    AddInfo(FString::Printf(TEXT("첫 회차 %d개 / 전체 %d개 / 반복 간격 %.2f초"),First,Seen.Num(),Link->DestructibleRockfallInterval));
    return true;
}
#endif


