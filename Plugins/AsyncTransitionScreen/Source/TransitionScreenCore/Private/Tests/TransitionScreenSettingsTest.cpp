#include "Misc/AutomationTest.h"
#include "TransitionScreenSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTransitionScreenSettingsDefaultsTest,
	"TransitionScreen.Settings.DefaultsAreSane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FTransitionScreenSettingsDefaultsTest::RunTest(const FString& Parameters)
{
	const UTransitionScreenSettings* Settings = GetDefault<UTransitionScreenSettings>();
	if (!TestNotNull(TEXT("CDO exists"), Settings))
	{
		return false;
	}

	// DefaultWidgetClass is deliberately not asserted here: it's a Config property, so any project
	// that sets it in DefaultGame.ini (as the example project does) legitimately changes the CDO's
	// value. Only the numeric tunables have a plugin-defined default worth locking down.
	TestEqual(TEXT("MinDisplayDurationSeconds default"), Settings->MinDisplayDurationSeconds, 1.5f);
	TestEqual(TEXT("FadeOutDurationSeconds default"), Settings->FadeOutDurationSeconds, 0.3f);
	TestEqual(TEXT("SecondaryTransitionDurationSeconds default"), Settings->SecondaryTransitionDurationSeconds, 0.0f);
	TestEqual(TEXT("ControllerWaitTimeoutSeconds default"), Settings->ControllerWaitTimeoutSeconds, 5.0f);
	TestEqual(TEXT("PreloadTimeoutSeconds default"), Settings->PreloadTimeoutSeconds, 15.0f);
	TestEqual(TEXT("WarmupFrameCount default"), Settings->WarmupFrameCount, 3);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
