#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionChargeSteering.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionChargeSteeringTest,
    "ProjectWH.Monster.Combat.ChampionChargeSteering",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionChargeSteeringTest::RunTest(const FString& Parameters)
{
    bool Locked = false;
    float Yaw = 0.f;
    // 먼 거리에서 옆으로 이동한 상대는 기존 초당 10도보다 확실히 따라가야 함
    for (int32 I = 0; I < 30; ++I)
        Yaw = WHChampionChargeSteering::UpdateYaw(Locked, Yaw, FVector(1000,1000,0), 1200, 1000+I*1000.f/60,
            I/60.f, 45,10,.35f,1.f/60,false);
    TestTrue(TEXT("초반 0.5초 추적이 기존 5도보다 큼"), Yaw > 15.f && Yaw < 23.f);
    TestFalse(TEXT("먼 거리에서는 방향 고정 안 함"), Locked);
    const float BeforeLock = Yaw;
    Yaw = WHChampionChargeSteering::UpdateYaw(Locked,Yaw,FVector(500,100,0),600,2000,1,45,10,.35f,.1f,false);
    TestTrue(TEXT("고속에서 접촉 예상 0.35초 이내면 방향 고정"), Locked);
    TestEqual(TEXT("방향 확정 순간부터 추가 회전 없음"),Yaw,BeforeLock);
    Yaw = WHChampionChargeSteering::UpdateYaw(Locked,Yaw,FVector(2000,-2000,0),2500,2000,1,45,10,.35f,.1f,false);
    TestEqual(TEXT("회피로 멀어져도 다시 추적하지 않음"),Yaw,BeforeLock);
    Locked=false;
    Yaw=WHChampionChargeSteering::UpdateYaw(Locked,0,FVector(-100,500,0),500,1000,0,45,10,0,.1f,false);
    TestTrue(TEXT("거리를 잠그지 않아도 지나친 상대에게 유턴하지 않음"),Locked && Yaw==0.f);
    Locked=false;
    Yaw=WHChampionChargeSteering::UpdateYaw(Locked,0,FVector(1000,-1000,0),1200,2000,1,45,10,.35f,.1f,false);
    TestEqual(TEXT("최고 속도에서는 초당 10도로 제한"),FMath::FindDeltaAngleDegrees(0,Yaw),-1.f);
    return true;
}
#endif
