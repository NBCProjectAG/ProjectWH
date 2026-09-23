#pragma once

#include "CoreMinimal.h"

// Pure C++, no UObject dependency -- unit-testable without booting the engine, same philosophy
// as FTransitionScreenStateMachine. Binds to FTransitionScreenStateMachine::ExtraGateBeforeHideDelay
// via UTransitionScreenMultiplayerSubsystem, which also owns resetting it between transitions.
class TRANSITIONSCREENMULTIPLAYER_API FPeerSyncGate
{
public:
	// Called by project code (typically a PlayerController) when the server RPCs that every
	// connected peer has finished loading.
	void NotifyAllPeersReady() { bAllPeersReady = true; }

	// Called once per transition (by UTransitionScreenMultiplayerSubsystem, on
	// UTransitionScreenSubsystem::OnTransitionBegan) so a previous transition's readiness doesn't
	// leak into the next one.
	void Reset() { bAllPeersReady = false; }

	bool IsReady() const { return bAllPeersReady; }

private:
	bool bAllPeersReady = false;
};
