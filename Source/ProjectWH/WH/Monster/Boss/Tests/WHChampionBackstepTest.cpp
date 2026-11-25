#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionBackstepAbility.h"
#include "WH/Combat/WHPersistentField.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionBackstepThreatTest,"ProjectWH.Monster.Champion.BackstepThreat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionBackstepThreatTest::RunTest(const FString& Parameters)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Player=World->SpawnActor<APawn>(Spawn);
    auto* PC=World->SpawnActor<APlayerController>(Spawn);World->AddController(PC);
    PC->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));PC->Possess(Player);
    Spawn.Instigator=Player;
    auto* Field=World->SpawnActor<AWHPersistentField>(FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
    Field->SetLifeSpan(6.f);
    TestTrue(TEXT("테스트 플레이어 빙의 완료"),Player->IsPlayerControlled());
    AddInfo(FString::Printf(TEXT("수명 %.2f, 충돌 %d, 반경 %.2f"),Field->GetLifeSpan(),int32(Cast<USphereComponent>(Field->GetRootComponent())->GetCollisionEnabled()),Cast<USphereComponent>(Field->GetRootComponent())->GetScaledSphereRadius()));
    TestTrue(TEXT("플레이어 장판 안의 보스 캡슐 감지"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector(0,0,125),40,125));
    TestTrue(TEXT("캡슐 가장자리가 닿아도 감지"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector(239,0,125),40,125));
    TestFalse(TEXT("범위 밖은 반응하지 않음"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector(300,0,125),40,125));
    TestFalse(TEXT("다른 층은 감지하지 않음"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector(0,0,500),40,125));
    Field->SetLifeSpan(.5f);
    TestFalse(TEXT("피해가 끝나고 사라지는 연출만 남으면 무시"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector::ZeroVector,40,125));
    Field->SetLifeSpan(6.f);Field->SetInstigator(nullptr);
    TestFalse(TEXT("플레이어가 만든 장판만 감지"),UWHChampionBackstepAbility::IsThreatAt(Field,FVector::ZeroVector,40,125));
    return true;
}
#endif
