#include "Misc/AutomationTest.h"
#include "TransitionScreenLibrary.h"
#include "TransitionScreenSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenLibraryDurationTest,
	"TransitionScreen.Multiplayer.CalculateTotalReadyDisplayDuration",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenLibraryDurationTest::RunTest(const FString& Parameters)
{
	const UTransitionScreenSettings* Settings = GetDefault<UTransitionScreenSettings>();
	const float Expected = 1.0f + Settings->FadeOutDurationSeconds + Settings->SecondaryTransitionDurationSeconds;

	TestEqual(TEXT("Base + FadeOut + Secondary"),
		UTransitionScreenLibrary::CalculateTotalReadyDisplayDuration(1.0f), Expected);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
