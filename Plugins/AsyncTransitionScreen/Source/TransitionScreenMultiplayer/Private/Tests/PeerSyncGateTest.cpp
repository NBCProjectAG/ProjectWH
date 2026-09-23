#include "Misc/AutomationTest.h"
#include "PeerSyncGate.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeerSyncGateTest,
	"TransitionScreen.Multiplayer.PeerSyncGateNotifyAndReset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPeerSyncGateTest::RunTest(const FString& Parameters)
{
	FPeerSyncGate Gate;
	TestFalse(TEXT("Starts not ready"), Gate.IsReady());

	Gate.NotifyAllPeersReady();
	TestTrue(TEXT("Ready after NotifyAllPeersReady"), Gate.IsReady());

	Gate.Reset();
	TestFalse(TEXT("Not ready again after Reset"), Gate.IsReady());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
