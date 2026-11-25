#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionMeleeAbility.h"
#include "Animation/AnimMontage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionComboTrackingTest,
    "ProjectWH.Monster.Combat.ChampionComboTracking", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHChampionComboTrackingTest::RunTest(const FString& Parameters)
{
    auto Turn = [](float Start, float Current, float Target, float Limit, float Step)
    { return UWHChampionMeleeAbility::CalculateTrackingYaw(Start, Current, Target, Limit, Step); };
    TestEqual(TEXT("옆으로 이동한 대상에게 한 번에 꺾지 않고 속도 제한"), Turn(0.f, 0.f, 45.f, 60.f, 9.f), 9.f);
    TestEqual(TEXT("왼쪽도 같은 속도로 추적"), Turn(0.f, 0.f, -45.f, 60.f, 9.f), -9.f);
    TestEqual(TEXT("등 뒤의 대상도 시작 방향에서 60도까지만"), Turn(0.f, 55.f, 150.f, 60.f, 9.f), 60.f);
    TestEqual(TEXT("반복해도 최대 각도가 누적되지 않음"), Turn(0.f, 60.f, 150.f, 60.f, 9.f), 60.f);
    TestEqual(TEXT("180도 경계에서도 가까운 쪽으로 회전"), Turn(170.f, 170.f, -170.f, 60.f, 9.f), 179.f);
    TestEqual(TEXT("경계를 건넌 뒤에도 목표 방향에 도착"), Turn(170.f, 179.f, -170.f, 60.f, 20.f), -170.f);
    TestEqual(TEXT("대상이 반대로 이동하면 부드럽게 되돌아감"), Turn(0.f, 45.f, -45.f, 60.f, 9.f), 36.f);
    TestEqual(TEXT("속도 0이면 회전 없음"), Turn(0.f, 20.f, 45.f, 60.f, 0.f), 20.f);
    auto* Ability = NewObject<UWHChampionMeleeAbility>();
    FWHMonsterMeleePattern Pattern;
    Pattern.PatternName = TEXT("ShortRunningSlam");
    Pattern.Montage = NewObject<UAnimMontage>();
    Pattern.StartDistance = 420.f;
    TestTrue(TEXT("처음에는 중거리 내려찍기 선택 가능"), Ability->IsPatternAvailable(Pattern, 300.f, 0., false, false));
    Ability->NextRunningSlamTime = 6.;
    Ability->LastMeleePattern = TEXT("ShortRunningSlam");
    TestFalse(TEXT("시간이 지나도 같은 내려찍기 연속 선택 금지"), Ability->IsPatternAvailable(Pattern, 300.f, 10., false, false));
    Ability->LastMeleePattern = TEXT("Slash");
    TestFalse(TEXT("다른 공격 뒤에도 쿨타임 전에 재사용 금지"), Ability->IsPatternAvailable(Pattern, 300.f, 5.9, false, false));
    TestTrue(TEXT("다른 공격을 거치고 쿨타임이 끝나면 다시 선택"), Ability->IsPatternAvailable(Pattern, 300.f, 6., false, false));
    Pattern.PatternName = TEXT("Slash");
    Pattern.StartDistance = 200.f;
    TestTrue(TEXT("일반 근접기는 내려찍기 쿨타임에 영향 없음"), Ability->IsPatternAvailable(Pattern, 190.f, 1., false, false));
    TestFalse(TEXT("일반 근접기 사거리 밖에서는 접근 필요"), Ability->IsPatternAvailable(Pattern, 300.f, 1., false, false));
    return true;
}
#endif
