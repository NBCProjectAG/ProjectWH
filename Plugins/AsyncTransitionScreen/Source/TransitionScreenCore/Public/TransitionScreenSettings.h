#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TransitionScreenSettings.generated.h"

class UUserWidget;

// UDeveloperSettings: adjustable in Project Settings without recompiling (reflects live in PIE),
// and its values ship with packaged builds. Deliberately not a GameInstanceSubsystem Blueprint
// subclass -- that pattern risks duplicate instances unless the C++ parent is marked Abstract.
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Async Transition Screen"))
class TRANSITIONSCREENCORE_API UTransitionScreenSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// Minimum time the transition screen stays visible once everything else is ready.
	UPROPERTY(Config, EditAnywhere, Category = "Transition")
	float MinDisplayDurationSeconds = 1.5f;

	// Time reserved for the project's own fade-out visual after OnTransitionScreenHidden fires.
	// Added to server-side hold timers rather than subtracted from client display time, so UI
	// changes to this value never eat into the "ready" display duration.
	UPROPERTY(Config, EditAnywhere, Category = "Transition")
	float FadeOutDurationSeconds = 0.3f;

	// Extra reserved time for a second transition effect (e.g. a cutscene) after the fade.
	UPROPERTY(Config, EditAnywhere, Category = "Transition")
	float SecondaryTransitionDurationSeconds = 0.0f;

	UPROPERTY(Config, EditAnywhere, Category = "Transition")
	TSoftClassPtr<UUserWidget> DefaultWidgetClass;

	// Safety timeout for WaitingController: if no local player controller shows up in time, the
	// subsystem proceeds anyway (and logs a warning) rather than hanging forever.
	UPROPERTY(Config, EditAnywhere, Category = "Timeouts")
	float ControllerWaitTimeoutSeconds = 5.0f;

	// Safety timeout for WaitingPreload: if asset preloading and/or the level load haven't
	// finished in time, the subsystem forces the transition through anyway (logs an error and
	// broadcasts UTransitionScreenSubsystem::OnTransitionPreloadTimedOut) instead of leaving the
	// screen stuck forever, which reads to players as a hang or a crash.
	UPROPERTY(Config, EditAnywhere, Category = "Timeouts")
	float PreloadTimeoutSeconds = 15.0f;

	// Frames to wait in WaitingWarmup before considering the renderer warmed up. Heavier scenes
	// (Nanite/Lumen-heavy levels, large material graphs) may need more than the default.
	UPROPERTY(Config, EditAnywhere, Category = "Transition", meta = (ClampMin = "1"))
	int32 WarmupFrameCount = 3;
};
