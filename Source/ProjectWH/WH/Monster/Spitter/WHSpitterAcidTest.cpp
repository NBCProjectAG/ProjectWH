#include "WHSpitterAcidCast.h"
#include "WH/Monster/Poison/WHMonsterPoisonState.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSpitterArcTest,"ProjectWH.Monster.Spitter.AcidArc",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHSpitterArcTest::RunTest(const FString& Parameters)
{
    // Unequal source/target elevations, both near and far, must still hit the fixed target.
    const FVector Origin(40,-30,135);
    for (const FVector Target : {FVector(450,20,0),FVector(900,-200,75),FVector(180,130,-80)})
    {
        for (float Duration : {.4f,1.f,2.f})
        {
            const float Height=160.f;
            const FVector Velocity=AWHSpitterAcidCast::LaunchVelocity(Origin,Target,Duration,Height);
            const float Gravity=8*Height/(Duration*Duration);
            TestTrue(TEXT("Start remains at mouth"),AWHSpitterAcidCast::EvaluateArc(Origin,Velocity,Gravity,0).Equals(Origin,.01f));
            TestTrue(TEXT("Fixed landing point at configured flight time"),AWHSpitterAcidCast::EvaluateArc(Origin,Velocity,Gravity,Duration).Equals(Target,.05f));
            const FVector Mid=AWHSpitterAcidCast::EvaluateArc(Origin,Velocity,Gravity,Duration*.5f);
            TestTrue(TEXT("Arc rises above straight mouth-to-floor trajectory"),FMath::IsNearlyEqual(float(Mid.Z-(Origin.Z+Target.Z)*.5),Height,.05f));
        }
    }
    TestFalse(TEXT("Zero duration is clamped to a finite launch velocity"),AWHSpitterAcidCast::LaunchVelocity(Origin,FVector::ZeroVector,0,160).ContainsNaN());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSpitterAcidPoisonTest,"ProjectWH.Monster.Spitter.AcidPoison",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHSpitterAcidPoisonTest::RunTest(const FString& Parameters)
{
    const FWHSpitterAcidSettings Acid;
    TestTrue(TEXT("Acid poison settings are valid"), Acid.Poison.IsValid());
    FWHMonsterPoisonState State;
    State.Start(0., 1000.f, 1000.f, Acid.Poison);
    TestFalse(TEXT("No immediate poison tick"), State.ConsumeTick(.9));
    float Health = 1000.f;
    for (int32 I = 1; I <= 5; ++I)
    {
        TestTrue(TEXT("One tick each second"), State.ConsumeTick(I));
        const float Damage = State.GetTickDamage(Health);
        TestTrue(TEXT("Uses current health before each tick"), FMath::IsNearlyEqual(Damage, Health * .05f));
        Health -= Damage;
        TestFalse(TEXT("No duplicate tick"), State.ConsumeTick(I));
    }
    TestTrue(TEXT("Five percent compounds over five seconds"), FMath::IsNearlyEqual(Health, 773.7809f, .001f));
    TestTrue(TEXT("Expires after five seconds"), State.HasExpired(5.));
    State.Start(0., 1000.f, 1000.f, Acid.Poison);
    TestFalse(TEXT("Reapplication never bursts"), State.Refresh(.5));
    TestEqual(TEXT("Reapplication stays at one stack"), State.Stacks, 1);
    TestTrue(TEXT("Reapplication does not delay tick"), State.ConsumeTick(1.));
    TestTrue(TEXT("Healing is reflected next tick"), FMath::IsNearlyEqual(State.GetTickDamage(1200.f), 60.f));
    TestFalse(TEXT("Duration extended on hit"), State.HasExpired(5.));
    TestTrue(TEXT("Extended duration expires"), State.HasExpired(5.5));
    return true;
}
#endif
