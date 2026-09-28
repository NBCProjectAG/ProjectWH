#include "Misc/AutomationTest.h"
#include "TransitionScreenStateMachine.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenStateMachine_AssetsOnlyTest,
	"TransitionScreen.StateMachine.AssetsOnlyStaysInWaitingPreload",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenStateMachine_AssetsOnlyTest::RunTest(const FString& Parameters)
{
	FTransitionScreenStateMachine Machine;
	Machine.Begin();
	TestTrue(TEXT("Begin() enters WaitingPreload"),
		Machine.GetCurrentState() == ETransitionScreenStateType::WaitingPreload);

	Machine.NotifyAssetsReady();
	TestTrue(TEXT("Assets-ready alone must not advance past WaitingPreload"),
		Machine.GetCurrentState() == ETransitionScreenStateType::WaitingPreload);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenStateMachine_OrderIndependenceTest,
	"TransitionScreen.StateMachine.AssetLevelOrderIndependence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenStateMachine_OrderIndependenceTest::RunTest(const FString& Parameters)
{
	{
		FTransitionScreenStateMachine Machine;
		Machine.Begin();
		Machine.NotifyAssetsReady();
		Machine.NotifyLevelReady();
		TestTrue(TEXT("Assets-then-Level reaches WaitingController"),
			Machine.GetCurrentState() == ETransitionScreenStateType::WaitingController);
	}
	{
		FTransitionScreenStateMachine Machine;
		Machine.Begin();
		Machine.NotifyLevelReady();
		Machine.NotifyAssetsReady();
		TestTrue(TEXT("Level-then-Assets reaches the same state (WaitingController)"),
			Machine.GetCurrentState() == ETransitionScreenStateType::WaitingController);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenStateMachine_FullSequenceTest,
	"TransitionScreen.StateMachine.FullSequenceReachesHidden",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenStateMachine_FullSequenceTest::RunTest(const FString& Parameters)
{
	FTransitionScreenStateMachine Machine;
	Machine.Begin();

	// One call cascading two already-satisfied steps: exercises the sequential if-chain fallthrough.
	Machine.NotifyAssetsReady();
	Machine.NotifyLevelReady();
	TestTrue(TEXT("Reaches WaitingController"), Machine.GetCurrentState() == ETransitionScreenStateType::WaitingController);

	Machine.NotifyControllerReady();
	TestTrue(TEXT("Reaches WaitingWarmup"), Machine.GetCurrentState() == ETransitionScreenStateType::WaitingWarmup);

	Machine.NotifyWarmupComplete();
	TestTrue(TEXT("Reaches WaitingHideDelay"), Machine.GetCurrentState() == ETransitionScreenStateType::WaitingHideDelay);

	Machine.NotifyHideDelayElapsed();
	TestTrue(TEXT("Reaches Hidden"), Machine.GetCurrentState() == ETransitionScreenStateType::Hidden);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenStateMachine_ExtraGateTest,
	"TransitionScreen.StateMachine.ExtraGateBlocksThenReleasesHideDelay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenStateMachine_ExtraGateTest::RunTest(const FString& Parameters)
{
	FTransitionScreenStateMachine Machine;
	bool bGateOpen = false;
	Machine.ExtraGateBeforeHideDelay.BindLambda([&bGateOpen]() { return bGateOpen; });

	Machine.Begin();
	Machine.NotifyAssetsReady();
	Machine.NotifyLevelReady();
	Machine.NotifyControllerReady();
	Machine.NotifyWarmupComplete();

	TestTrue(TEXT("A bound-but-closed gate holds the machine in WaitingWarmup"),
		Machine.GetCurrentState() == ETransitionScreenStateType::WaitingWarmup);

	bGateOpen = true;
	Machine.Evaluate();
	TestTrue(TEXT("Opening the gate lets the machine advance to WaitingHideDelay"),
		Machine.GetCurrentState() == ETransitionScreenStateType::WaitingHideDelay);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenStateMachine_LocalReadyTest,
	"TransitionScreen.StateMachine.LocalReadyFiresExactlyOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenStateMachine_LocalReadyTest::RunTest(const FString& Parameters)
{
	FTransitionScreenStateMachine Machine;
	bool bGateOpen = false;
	int32 LocalReadyCount = 0;
	Machine.ExtraGateBeforeHideDelay.BindLambda([&bGateOpen]() { return bGateOpen; });
	Machine.OnLocalReady.AddLambda([&LocalReadyCount]() { ++LocalReadyCount; });

	Machine.Begin();
	Machine.NotifyAssetsReady();
	Machine.NotifyLevelReady();
	Machine.NotifyControllerReady();
	Machine.NotifyWarmupComplete();
	Machine.Evaluate(); // re-entering Evaluate() while still gated must not double-fire OnLocalReady

	TestEqual(TEXT("OnLocalReady fires exactly once even if Evaluate() re-runs while gated"), LocalReadyCount, 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
