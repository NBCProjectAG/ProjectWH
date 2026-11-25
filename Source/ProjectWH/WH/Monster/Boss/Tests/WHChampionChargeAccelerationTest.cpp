#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionChargeRootMotion.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionChargeAccelerationTest,
    "ProjectWH.Monster.Combat.ChampionChargeAcceleration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHChampionChargeAccelerationTest::RunTest(const FString& Parameters)
{
    auto Speed = [](float Time) { return 1000.f * FWHChampionChargeRootMotion::SpeedMultiplierAt(Time, 1.f, 2.f); };
    TestEqual(TEXT("출발은 기존 속도"), Speed(0.f), 1000.f);
    TestEqual(TEXT("0.5초에 중간 속도"), Speed(.5f), 1500.f);
    TestEqual(TEXT("1초에 최고 속도"), Speed(1.f), 2000.f);
    TestEqual(TEXT("남은 시간은 최고 속도 유지"), Speed(2.f), 2000.f);
    TestEqual(TEXT("가속 시간이 0이면 즉시 최고 속도"), FWHChampionChargeRootMotion::SpeedMultiplierAt(0.f, 0.f, 2.f), 2.f);
    TestEqual(TEXT("최고 배율은 출발 속도 아래로 내려가지 않음"), FWHChampionChargeRootMotion::SpeedMultiplierAt(2.f, 1.f, .5f), 1.f);
    FWHChampionChargeRootMotion Source;
    Source.bInLocalSpace = true;
    Source.AccelerationTime = .8f;
    TUniquePtr<FRootMotionSource> Copy(Source.Clone());
    TestTrue(TEXT("복제된 이동도 같은 가속 설정"), Source.Matches(Copy.Get()));
    static_cast<FWHChampionChargeRootMotion*>(Copy.Get())->AccelerationTime = 1.5f;
    TestFalse(TEXT("가속 시간이 다르면 다른 이동 설정"), Source.Matches(Copy.Get()));
    return true;
}
#endif
