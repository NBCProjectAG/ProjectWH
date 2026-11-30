#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionPhaseTwoAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionRoarPulse.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionPhaseTwoTest, "ProjectWH.Monster.Champion.PhaseTwo",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionPhaseTwoTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* M = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    auto* ASC = M->GetAbilitySystemComponent();
    ASC->InitAbilityActorInfo(M, M);
    ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(M->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
    auto* S = NewObject<UWHChampionCombatComponent>(M);
    S->RegisterComponent();
    ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 100.f);
    ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 51.f);
    S->UpdatePhaseTwoRequest();
    TestFalse(TEXT("절반 초과에서는 예약 안 함"), S->IsPhaseTwoPending());
    ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 50.f);
    S->UpdatePhaseTwoRequest();
    TestTrue(TEXT("정확히 절반부터 예약"), S->IsPhaseTwoPending());
    TestFalse(TEXT("예약만으로 페이즈가 바뀌지 않음"), S->bPhaseTwo);
    ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 70.f);
    S->UpdatePhaseTwoRequest();
    TestTrue(TEXT("회복해도 예약 유지"), S->IsPhaseTwoPending());
    // 모션 누락으로 시작에 실패해도 무적/공격 태그가 남지 않아야 함
    S->PhaseTwoRoarMontage.Reset();
    const auto Handle = S->GetPhaseTwoHandle(ASC);
    ASC->TryActivateAbility(Handle);
    TestFalse(TEXT("실패 후 무적 회수"), ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"))));
    TestFalse(TEXT("실패 후 공격 상태 회수"), ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"))));
    TestFalse(TEXT("실패한 포효는 페이즈 확정 안 함"), S->bPhaseTwo);
    S->CompletePhaseTwo();
    S->UpdatePhaseTwoRequest();
    TestTrue(TEXT("정상 완료로 2페이즈 확정"), S->bPhaseTwo);
    TestFalse(TEXT("완료 뒤 재예약 안 함"), S->IsPhaseTwoPending());
    TestEqual(TEXT("가까운 대상은 한 파동 거리만 이동"), AWHChampionRoarPulse::PushGoal(200.f,650.f,120.f),320.f);
    TestEqual(TEXT("경계 근처는 남은 거리만 이동"), AWHChampionRoarPulse::PushGoal(600.f,650.f,120.f),650.f);
    TestEqual(TEXT("경계 밖은 밀지 않음"), AWHChampionRoarPulse::PushGoal(700.f,650.f,120.f),700.f);
    TestEqual(TEXT("정확한 경계도 밀지 않음"), AWHChampionRoarPulse::PushGoal(650.f,650.f,120.f),650.f);
    TestEqual(TEXT("음수 밀기 거리로 끌어당기지 않음"), AWHChampionRoarPulse::PushGoal(200.f,650.f,-120.f),200.f);
    return true;
}
#endif
