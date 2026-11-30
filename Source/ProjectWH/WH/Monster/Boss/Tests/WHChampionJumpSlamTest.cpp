#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionJumpSlamAbility.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionJumpSlamTest,"ProjectWH.Monster.Champion.JumpSlam",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionJumpSlamTest::RunTest(const FString& Parameters)
{
    auto Duration=[](float D){return UWHChampionJumpSlamAbility::FlightDuration(D,350.f,1500.f,2500.f,.85f,1.05f,1.575f);};
    TestEqual(TEXT("근거리 공중 시간"),Duration(350),.85f);
    TestEqual(TEXT("중간 거리 기존 공중 시간"),Duration(1500),1.05f);
    TestEqual(TEXT("원거리 공중 시간 1.5배"),Duration(2500),1.575f);
    TestEqual(TEXT("거리 초과 시 시간 상한"),Duration(4000),1.575f);
    TestTrue(TEXT("기준 거리에서 시간 연속"),FMath::Abs(Duration(1499.99f)-Duration(1500.01f))<.001f);
    TestTrue(TEXT("설정 거리 역전에도 유효한 시간"),FMath::IsFinite(UWHChampionJumpSlamAbility::FlightDuration(1000,2500,1500,350,.85f,1.05f,1.575f)));
    const FVector Start(0,0,125),End(900,200,175);
    auto Position=[&](float T){ return UWHChampionJumpSlamAbility::FlightPosition(Start,End,T,.5f,1.f,1.55f,300.f); };
    TestTrue(TEXT("도약 시 캡슐 위치 연속"),Position(.5f).Equals(Start,.001f));
    TestTrue(TEXT("착지 시 고정 지점에 도달"),Position(1.55f).Equals(End,.001f));
    TestEqual(TEXT("바닥 높이가 달라도 최고점은 지정 시각"),Position(1.f).Z,475.0);
    for(int32 I=0; I<=105; ++I)
        TestTrue(TEXT("상승·하강 중 최고점을 넘지 않음"),Position(.5f+I*.01f).Z<=475.001f);
    TestTrue(TEXT("최고점 전후 이동이 연속"),FVector::Dist(Position(.9999f),Position(1.0001f))<.3f);
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* M=World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    auto* ASC=M->GetAbilitySystemComponent(); ASC->InitAbilityActorInfo(M,M);
    auto* S=NewObject<UWHChampionCombatComponent>(M); S->RegisterComponent();
    TestFalse(TEXT("1페이즈에는 능력을 부여하지 않음"),S->GetJumpSlamHandle(ASC).IsValid());
    S->bPhaseTwo=true; S->JumpSlamMontage.Reset();
    const auto H=S->GetJumpSlamHandle(ASC); TestTrue(TEXT("2페이즈에서만 부여"),H.IsValid());
    ASC->TryActivateAbility(H);
    TestFalse(TEXT("모션·타깃 누락 시 공격 태그 회수"),ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"))));
    TestEqual(TEXT("기본 피해 반경 3m"),S->JumpSlamRadius,300.f);
    return true;
}
#endif
