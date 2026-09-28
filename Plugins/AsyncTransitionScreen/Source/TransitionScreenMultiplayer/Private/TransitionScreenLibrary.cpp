#include "TransitionScreenLibrary.h"
#include "TransitionScreenSettings.h"

float UTransitionScreenLibrary::CalculateTotalReadyDisplayDuration(float BaseReadyDisplayDurationSeconds)
{
	const UTransitionScreenSettings* Settings = GetDefault<UTransitionScreenSettings>();
	return BaseReadyDisplayDurationSeconds + Settings->FadeOutDurationSeconds + Settings->SecondaryTransitionDurationSeconds;
}
