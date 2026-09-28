#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TransitionScreenLibrary.generated.h"

// Deliberately not a base GameMode class -- the plugin can't know a project's GameMode hierarchy,
// so it stays a calculation helper a project's own GameMode calls (see the header comment on
// UTransitionScreenMultiplayerSubsystem for the rest of the integration pattern).
UCLASS()
class TRANSITIONSCREENMULTIPLAYER_API UTransitionScreenLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// BaseReadyDisplayDurationSeconds + UTransitionScreenSettings::FadeOutDurationSeconds +
	// SecondaryTransitionDurationSeconds. Intended for the SERVER to delay its own ServerTravel()
	// call by, so the travel doesn't cut the "ready" display short -- clients determine their own
	// hold time locally from UTransitionScreenSettings::MinDisplayDurationSeconds and don't need
	// this value sent to them.
	UFUNCTION(BlueprintPure, Category = "TransitionScreen")
	static float CalculateTotalReadyDisplayDuration(float BaseReadyDisplayDurationSeconds);
};
