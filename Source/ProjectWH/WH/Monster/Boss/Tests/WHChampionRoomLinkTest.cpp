#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/WHChampionRoomLinkComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/Phases/WHRoomPhaseComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionRoomLinkTest,
    "ProjectWH.Monster.Boss.RoomLink", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHChampionRoomLinkTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Owner = World->SpawnActor<AActor>(Spawn);
    auto* Arena = World->SpawnActor<AWHChampionArena>(Spawn);
    auto* Room = NewObject<UWHRoomComponent>(Owner);
    Owner->AddInstanceComponent(Room); Room->RegisterComponent();
    auto* Phase = NewObject<UWHRoomPhaseComponent>(Owner);
    Owner->AddInstanceComponent(Phase); Phase->RegisterComponent();
    auto* Link = NewObject<UWHChampionRoomLinkComponent>(Owner);
    Owner->AddInstanceComponent(Link); Link->RegisterComponent();
    Link->ArenaOverride = Arena;
    Room->InitRoom({});
    Room->ConfigureManualClearRule();
    Owner->DispatchBeginPlay();
    Room->StartRoom();
    TestEqual(TEXT("방 시작은 1페이즈"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Phase1);

    auto* Boss = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    auto* Settings = NewObject<UWHChampionCombatComponent>(Boss);
    Boss->AddInstanceComponent(Settings); Settings->RegisterComponent();
    // 다른 방의 보스를 전역 검색으로 가져오지 않는지 먼저 확인한다.
    TestNull(TEXT("등록 전에는 구역 미지정"), Settings->CombatArena.Get());
    Room->RegisterRoomMonster(Boss);
    TestEqual(TEXT("등록 즉시 구역 지정"), Settings->CombatArena.Get(), Arena);
    TestEqual(TEXT("등록만으로 2페이즈 전환 안 함"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Phase1);
    Room->RegisterRoomMonster(Boss);
    Settings->OnPhaseTwoRoarStarted.Broadcast();
    TestEqual(TEXT("대포효 시작 시 방 2페이즈"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Phase2);
    Settings->OnPhaseTwoRoarStarted.Broadcast();
    TestEqual(TEXT("중복 포효로 3페이즈 진입 안 함"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Phase2);
    Room->ClearRoom();
    TestEqual(TEXT("방 종료 시 페이즈 종료"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Finished);
    TestNull(TEXT("방 종료 시 지정했던 구역 해제"), Settings->CombatArena.Get());
    Settings->OnPhaseTwoRoarStarted.Broadcast();
    TestEqual(TEXT("종료 후 포효 무시"), Phase->GetCurrentPhase(), EWHRoomPhaseType::Finished);
    return true;
}
#endif
