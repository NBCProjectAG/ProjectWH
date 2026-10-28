#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHMonsterWeaponHitbox.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterWeaponHitboxTest,
    "ProjectWH.Monster.Combat.WeaponHitbox", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterWeaponHitboxTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Owner = World->SpawnActor<AActor>(Spawn);
    auto* Box = NewObject<UWHMonsterWeaponHitbox>(Owner);
    Owner->SetRootComponent(Box);
    Box->RegisterComponent();
    Box->SetBoxExtent(FVector(10.f));
    auto* Target = World->SpawnActor<ACharacter>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator, Spawn);
    Target->GetCapsuleComponent()->SetCollisionObjectType(ECC_Pawn);
    Target->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    TestEqual(TEXT("무기는 밀어내는 물리 충돌 없음"), Box->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
    Box->OpenWindow();
    TestFalse(TEXT("공격 시작 전 노티파이는 무시"), Box->IsHitWindowOpen());
    Box->BeginAttack();
    TestFalse(TEXT("준비 동작 중 판정 없음"), Box->IsHitWindowOpen());
    Box->OpenWindow();
    Box->SetWorldLocation(FVector(100.f,0.f,0.f));
    Box->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("기본 설정은 일반 Pawn 제외"), Box->HitActors.Num(), 0);
    auto* PC = World->SpawnActor<APlayerController>(Spawn);
    World->AddController(PC);
    PC->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
    PC->Possess(Target);
    Box->CloseWindow();
    Box->SetWorldLocation(FVector(-100.f,0.f,0.f));
    Box->OpenWindow();
    Box->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("검이 닿기 전에는 접촉 없음"), Box->HitActors.Num(), 0);
    Box->SetWorldLocation(FVector(250.f,0.f,0.f));
    Box->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("프레임 사이를 지나간 검도 감지"), Box->HitActors.Contains(Target));
    Box->SetWorldLocation(FVector(100.f,0.f,0.f));
    Box->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("한 타격 구간에서 같은 대상은 한 번"), Box->HitActors.Num(), 1);
    Box->CloseWindow();
    Box->OpenWindow();
    TestEqual(TEXT("연격 다음 타격은 접촉 목록 초기화"), Box->HitActors.Num(), 0);
    Box->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("다음 타격에서 같은 플레이어 재접촉 가능"), Box->HitActors.Num(), 1);
    Box->RepeatHitInterval=.3f;
    const double FirstContact=Box->LastContactTimes.FindRef(Target);
    Box->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestEqual(TEXT("돌진 재타격 간격 전에는 다시 접촉하지 않음"),Box->LastContactTimes.FindRef(Target),FirstContact);
    Box->TickComponent(.21f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("돌진 간격이 지나면 같은 대상 재타격"),Box->LastContactTimes.FindRef(Target)>FirstContact);
    Box->EndAttack();
    TestEqual(TEXT("돌진 종료 후 다음 일반 공격은 단타 설정 복구"),Box->RepeatHitInterval,0.f);
    Box->OpenWindow();
    TestFalse(TEXT("종료 후 남은 노티파이는 판정 재개 불가"), Box->IsHitWindowOpen());
    return true;
}
#endif
