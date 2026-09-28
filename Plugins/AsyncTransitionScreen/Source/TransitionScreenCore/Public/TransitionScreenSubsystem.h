#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "TransitionScreenStateMachine.h"
#include "TransitionScreenTypes.h"
#include "ITransitionScreenAssetPreloader.h"
#include "TransitionScreenSubsystem.generated.h"

class UUserWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTransitionScreenHidden);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTransitionPreloadTimedOut);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTransitionBegan, const FTransitionRequest&, Request);
DECLARE_MULTICAST_DELEGATE(FOnLocalWarmupAndAssetsReady);

// Thin engine adapter around FTransitionScreenStateMachine: owns the real FTSTicker timers,
// widget lifetime, asset preloading and level-load hookup. Keep engine-specific code here --
// the state machine itself must stay pure C++ and testable without booting the engine.
UCLASS()
class TRANSITIONSCREENCORE_API UTransitionScreenSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual UWorld* GetWorld() const override;

	// Shows the widget, starts asset preload, opens TargetLevel, and drives the state machine
	// through to Hidden. Ignored (with a warning) if a transition is already in progress. Safe to
	// call from inside an OnTransitionScreenHidden/OnTransitionPreloadTimedOut handler -- such a
	// call is deferred to next tick instead of recursing into the middle of the current state
	// change.
	UFUNCTION(BlueprintCallable, Category = "TransitionScreen")
	void RequestTransition(const FTransitionRequest& Request);

	UFUNCTION(BlueprintPure, Category = "TransitionScreen")
	ETransitionScreenStateType GetCurrentState() const { return StateMachine.GetCurrentState(); }

	// Broadcast the moment controller+warmup+assets are all locally ready, before any multiplayer
	// peer-sync gate is even checked. Nothing needs to bind this for single-player to work; the
	// Multiplayer module (or project code) binds it to report readiness to the server.
	FOnLocalWarmupAndAssetsReady OnLocalWarmupAndAssetsReady;

	// Broadcast the moment a transition begins (Idle -> WaitingPreload), with the request that
	// triggered it. Symmetric counterpart to OnTransitionScreenHidden. The Multiplayer module uses
	// this to reset its peer-sync gate per-transition based on Request.bRequiresPeerSync.
	UPROPERTY(BlueprintAssignable, Category = "TransitionScreen")
	FOnTransitionBegan OnTransitionBegan;

	// Synchronous broadcast when the screen actually hides. Subscribers (e.g. a UI fade widget)
	// must react synchronously inside this callback -- deferring to next frame reintroduces the
	// one-frame gap this whole system exists to avoid.
	UPROPERTY(BlueprintAssignable, Category = "TransitionScreen")
	FOnTransitionScreenHidden OnTransitionScreenHidden;

	// Fires if WaitingPreload doesn't finish within Settings->PreloadTimeoutSeconds. The
	// transition proceeds anyway (the alternative -- a screen stuck forever -- reads to players
	// as a hang or crash), but the project gets a chance to react: show an error toast, log
	// telemetry, etc. See UTransitionScreenSettings::PreloadTimeoutSeconds.
	UPROPERTY(BlueprintAssignable, Category = "TransitionScreen")
	FOnTransitionPreloadTimedOut OnTransitionPreloadTimedOut;

	// Replaces the default UAssetManager-based preloader. Call before RequestTransition.
	void SetAssetPreloader(TUniquePtr<ITransitionScreenAssetPreloader> InPreloader);

	// Binds (or, passed a default-constructed delegate, clears) the state machine's
	// ExtraGateBeforeHideDelay. Exposed so the Multiplayer module (or project code) can gate
	// WaitingHideDelay on something -- e.g. "all peers ready" -- without Core knowing what that
	// something is. Safe to call at any time, including mid-transition.
	void SetExtraGate(FTransitionScreenStateMachine::FExtraGateDelegate InGate);

	// Re-checks ExtraGateBeforeHideDelay right now instead of waiting for the next Notify*() call.
	// Necessary because flipping whatever bool/state the gate delegate reads (e.g.
	// FPeerSyncGate::NotifyAllPeersReady()) doesn't by itself make the state machine look at it
	// again -- Evaluate() only re-runs in response to a Notify*() call. Call this right after
	// whatever made the gate's answer change.
	void ReevaluatePendingGate();

private:
	void HandleStateChanged(ETransitionScreenStateType OldState, ETransitionScreenStateType NewState);
	void HandleTimerRequested(ETransitionScreenStateType ForState);
	void HandleLocalReady();
	void HandleAssetsPreloaded();
	void HandleLevelPostLoad(UWorld* LoadedWorld);

	void ShowWidget();
	void HideWidget();

	void StartPreloadTimeoutTicker();
	void StartControllerWaitTicker();
	void StartWarmupTicker();
	void StartHideDelayTicker();
	void ClearAllTickers();

	FTransitionScreenStateMachine StateMachine;
	TUniquePtr<ITransitionScreenAssetPreloader> AssetPreloader;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ActiveWidget;

	FTransitionRequest ActiveRequest;

	FTSTicker::FDelegateHandle PreloadTimeoutTickerHandle;
	FTSTicker::FDelegateHandle ControllerWaitTickerHandle;
	FTSTicker::FDelegateHandle WarmupTickerHandle;
	FTSTicker::FDelegateHandle HideDelayTickerHandle;

	int32 WarmupFramesRemaining = 0;

	FDelegateHandle PostLoadMapDelegateHandle;

	// Set for the duration of HandleStateChanged() so a reentrant RequestTransition() call (e.g.
	// from inside an OnTransitionScreenHidden handler) can detect it's mid-broadcast and defer
	// itself to next tick instead of recursing.
	bool bIsHandlingStateChange = false;
};
