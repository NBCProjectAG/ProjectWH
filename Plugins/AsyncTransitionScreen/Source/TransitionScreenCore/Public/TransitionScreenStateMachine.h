#pragma once

#include "CoreMinimal.h"
#include "TransitionScreenStateType.h"

TRANSITIONSCREENCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogTransitionScreen, Log, All);

// Pure C++ state machine, no UObject/engine dependency, so it can be unit tested without
// booting the engine. UTransitionScreenSubsystem owns one and adapts it to real engine events
// (FTSTicker, widget creation, level load delegates, etc).
//
// Evaluate() is a sequential if-chain, not a switch: each satisfied step falls through into the
// next check within the same call, so one Notify*() can cascade the state through several steps
// in a single Evaluate(). Do not reorder the checks in Evaluate() — the physical code order is
// the transition order.
class TRANSITIONSCREENCORE_API FTransitionScreenStateMachine
{
public:
	void Begin();
	void Evaluate();
	void ResetTransitionState();

	void NotifyAssetsReady();
	void NotifyLevelReady();
	void NotifyControllerReady();
	void NotifyWarmupComplete();
	// Fires when the adapter's minimum-display-duration hold timer elapses (WaitingHideDelay -> Hidden).
	void NotifyHideDelayElapsed();

	ETransitionScreenStateType GetCurrentState() const { return CurrentState; }

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStateChanged, ETransitionScreenStateType /*Old*/, ETransitionScreenStateType /*New*/);
	FOnStateChanged OnStateChanged;

	// Fired once when entering a state that needs a real-world timer/ticker started
	// (WaitingController safety timeout, WaitingWarmup frame wait, WaitingHideDelay hold).
	// The adapter (Subsystem) owns the actual FTSTicker and calls the matching Notify*() when it fires.
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnTimerRequested, ETransitionScreenStateType /*ForState*/);
	FOnTimerRequested OnTimerRequested;

	// Fires exactly once per transition, the moment controller+warmup+assets are ALL ready --
	// i.e. right when WaitingWarmup's own condition is satisfied, before ExtraGateBeforeHideDelay
	// is even consulted. This is what a multiplayer extension binds to know when to report local
	// readiness to the server; tying it to a WaitingHideDelay state change instead would be too
	// late, since entering WaitingHideDelay already requires the gate to have passed.
	DECLARE_MULTICAST_DELEGATE(FOnLocalReady);
	FOnLocalReady OnLocalReady;

	// Extension point for the Multiplayer module: if bound, WaitingWarmup must be passed AND this
	// delegate must return true before advancing to WaitingHideDelay. Core has no idea what this
	// gate means; it just polls it every Evaluate() while sitting in WaitingWarmup.
	DECLARE_DELEGATE_RetVal(bool, FExtraGateDelegate);
	FExtraGateDelegate ExtraGateBeforeHideDelay;

private:
	void SetState(ETransitionScreenStateType NewState);

	ETransitionScreenStateType CurrentState = ETransitionScreenStateType::Idle;

	bool bAssetsReady = false;
	bool bLevelReady = false;
	bool bControllerReady = false;
	bool bWarmupComplete = false;
	bool bHideDelayElapsed = false;
	bool bLocalReadyBroadcast = false;
};
