#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionTripleStompAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionLandingShockwave.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionTripleStompTest,"ProjectWH.Monster.Champion.TripleStomp",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionTripleStompTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("1타→2타 착지 간격 1초"),FMath::IsNearlyEqual(UWHChampionTripleStompAbility::ImpactTime(1)-UWHChampionTripleStompAbility::ImpactTime(0),1.f,.0001f));
    TestTrue(TEXT("2타→3타 착지 간격 3초"),FMath::IsNearlyEqual(UWHChampionTripleStompAbility::ImpactTime(2)-UWHChampionTripleStompAbility::ImpactTime(1),3.f,.0001f));
    TestTrue(TEXT("낮은 프레임에서도 파동이 지나간 상대 판정"),AWHChampionLandingShockwave::CrossesFront(500,40,400,650));
    TestFalse(TEXT("아직 파동이 도착하지 않은 상대 제외"),AWHChampionLandingShockwave::CrossesFront(800,40,400,650));
    TestFalse(TEXT("파동이 지나간 뒤 들어온 상대 제외"),AWHChampionLandingShockwave::CrossesFront(300,40,400,650));
    TestTrue(TEXT("1~2타 간격을 절반으로 줄이면 해당 구간은 2배속"),FMath::IsNearlyEqual(UWHChampionTripleStompAbility::SegmentPlayRate(1,.5f,3.f),2.f,.0001f));
    TestTrue(TEXT("2~3타를 6초로 늘리면 해당 구간은 0.5배속"),FMath::IsNearlyEqual(UWHChampionTripleStompAbility::SegmentPlayRate(2,1.f,6.f),.5f,.0001f));
    TestEqual(TEXT("첫 준비와 마지막 회복은 원래 속도"),UWHChampionTripleStompAbility::SegmentPlayRate(3,.5f,6.f),1.f);
    TestTrue(TEXT("늘어난 간격만큼 행동 트리 제한시간도 연장"),FMath::IsNearlyEqual(UWHChampionTripleStompAbility::PlaybackDuration(6.6f,2.f,6.f),10.6f));
    TestTrue(TEXT("잘못된 0초 입력도 유효한 재생속도로 제한"),FMath::IsFinite(UWHChampionTripleStompAbility::SegmentPlayRate(1,0.f,0.f)));
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* M=World->SpawnActor<AWHMonsterCharacterBase>(Spawn);auto* ASC=M->GetAbilitySystemComponent();ASC->InitAbilityActorInfo(M,M);
    auto* S=NewObject<UWHChampionCombatComponent>(M);S->RegisterComponent();
    TestFalse(TEXT("1페이즈에서는 능력을 부여하지 않음"),S->GetTripleStompHandle(ASC).IsValid());
    S->bPhaseTwo=true;S->TripleStompMontage.Reset();
    const auto H=S->GetTripleStompHandle(ASC);TestTrue(TEXT("2페이즈에서만 부여"),H.IsValid());
    ASC->TryActivateAbility(H);
    TestFalse(TEXT("설정 누락 시 공격 상태가 남지 않음"),ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"))));
    S->bEnableTripleStomp=false;TestFalse(TEXT("사용 해제 설정 반영"),S->GetTripleStompHandle(ASC).IsValid());
    return true;
}
#endif
