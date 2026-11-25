#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/Boss/Champion/WHChampionAIController.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "Components/BoxComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionArenaTest,
    "ProjectWH.Monster.Boss.Arena", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHChampionArenaTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    World->CreateAISystem();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Arena = World->SpawnActor<AWHChampionArena>(Spawn);
    Arena->Bounds->SetBoxExtent(FVector(500.f, 300.f, 200.f));
    Arena->SetActorLocation(FVector(1000.f, 0.f, 0.f));
    Arena->SetActorRotation(FRotator(0.f, 90.f, 0.f));
    TestTrue(TEXT("회전한 방 안쪽 판정"), Arena->ContainsLocation(FVector(1000.f, 400.f, 0.f)));
    TestFalse(TEXT("회전한 방 바깥 판정"), Arena->ContainsLocation(FVector(1400.f, 0.f, 0.f)));
    TestFalse(TEXT("방 위층은 제외"), Arena->ContainsLocation(FVector(1000.f, 0.f, 400.f)));
    Arena->SetActorLocation(FVector::ZeroVector);
    Arena->SetActorRotation(FRotator::ZeroRotator);
    auto* Boss = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    auto* AI = World->SpawnActor<AWHChampionAIController>(Spawn);
    AI->Possess(Boss);
    auto* Settings = Boss->FindComponentByClass<UWHChampionCombatComponent>();
    if (!TestNotNull(TEXT("보스 설정 생성"), Settings)) return false;
    auto* Player = World->SpawnActor<AWHCharacter>(Spawn);
    auto* PC = World->SpawnActor<APlayerController>(Spawn);
    World->AddController(PC);
    PC->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
    PC->Possess(Player);
    TestTrue(TEXT("테스트 플레이어 제어 확인"), Player->IsPlayerControlled());
    TestNull(TEXT("방 미지정이면 전투 시작 안 함"), AI->RefreshArenaTarget());
    Settings->CombatArena = Arena;
    Player->SetActorLocation(FVector(2000.f, 0.f, 0.f));
    TestNull(TEXT("방 밖 플레이어 무시"), AI->RefreshArenaTarget());
    Player->SetActorLocation(FVector(200.f, 0.f, 0.f));
    TestEqual(TEXT("입장 시 대상 지정"), AI->RefreshArenaTarget(), static_cast<AActor*>(Player));
    TestTrue(TEXT("입장 연출 시작"), Settings->IsEntrancePlaying());
    Settings->EndEntrance();
    AI->RefreshArenaTarget();
    TestFalse(TEXT("같은 교전에서 연출 반복 안 함"), Settings->IsEntrancePlaying());
    // 일반 몬스터의 접근 실패 처리로 대상이 지워져도 보스방 안에서는 즉시 복구
    AI->GetBlackboardComponent()->ClearValue(TEXT("TargetActor"));
    TestEqual(TEXT("시야 정보 없이 대상 유지"), AI->RefreshArenaTarget(), static_cast<AActor*>(Player));
    auto* SecondPlayer = World->SpawnActor<AWHCharacter>(Spawn);
    auto* SecondPC = World->SpawnActor<APlayerController>(Spawn);
    World->AddController(SecondPC);
    SecondPC->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
    SecondPC->Possess(SecondPlayer);
    SecondPlayer->SetActorLocation(FVector(100.f, 0.f, 0.f));
    TestEqual(TEXT("더 가까운 플레이어가 들어와도 기존 대상 유지"), AI->RefreshArenaTarget(), static_cast<AActor*>(Player));
    Player->SetActorLocation(FVector(2000.f, 0.f, 0.f));
    TestEqual(TEXT("기존 대상 퇴장 시 방 안의 다른 플레이어 추적"), AI->RefreshArenaTarget(), static_cast<AActor*>(SecondPlayer));
    TestFalse(TEXT("대상 교체만으로 입장 연출 반복 안 함"), Settings->IsEntrancePlaying());
    SecondPlayer->HandleDeath();
    TestNull(TEXT("방 안의 사망한 플레이어는 추적하지 않음"), AI->RefreshArenaTarget());
    TestNull(TEXT("살아 있는 플레이어 퇴장 시 대상 해제"), AI->RefreshArenaTarget());
    TestFalse(TEXT("퇴장 시 연출 정리"), Settings->IsEntrancePlaying());
    Player->SetActorLocation(FVector(200.f, 0.f, 0.f));
    AI->RefreshArenaTarget();
    TestFalse(TEXT("벽 충돌 등으로 경계 이탈 후 돌아와도 입장 연출 재생 안 함"), Settings->IsEntrancePlaying());
    TestEqual(TEXT("재진입 후 플레이어 추적은 정상 재개"), AI->RefreshArenaTarget(), static_cast<AActor*>(Player));
    AI->UnPossess();
    TestFalse(TEXT("제어 해제 시 연출 정리"), Settings->IsEntrancePlaying());
    return true;
}
#endif
