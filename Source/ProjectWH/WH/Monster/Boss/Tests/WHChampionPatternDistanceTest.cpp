#include "Misc/AutomationTest.h"
#include "WH/Monster/Boss/Champion/WHChampionPatternDistance.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionPatternDistanceTest,"ProjectWH.Monster.Champion.PatternDistance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionPatternDistanceTest::RunTest(const FString& Parameters)
{
    using namespace WHChampionPatternDistance;
    TestEqual(TEXT("기존 18m 설정도 1타 안쪽 5m로 제한"),StompStartRange(1800,600),500.f);
    TestEqual(TEXT("더 짧게 설정한 사용 거리 유지"),StompStartRange(300,600),300.f);
    TestEqual(TEXT("1타 반경을 줄이면 사용 거리도 축소"),StompStartRange(1800,400),300.f);
    TestFalse(TEXT("상대가 앞에 있으면 계속 돌진"),ShouldEndMiss(1,200,false,false));
    TestFalse(TEXT("출발 직후 방향 오차로 끊지 않음"),ShouldEndMiss(.1f,-200,false,false));
    TestTrue(TEXT("빗나가서 뒤로 지나치면 회복"),ShouldEndMiss(.8f,-200,false,false));
    TestFalse(TEXT("적중한 돌진은 기존 종료 유지"),ShouldEndMiss(.8f,-200,true,false));
    TestFalse(TEXT("붙잡힌 상대는 빗나감 처리 안 함"),ShouldEndMiss(.8f,-200,false,true));
    return true;
}
#endif
