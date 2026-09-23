#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PeerSyncGate.h"
#include "TransitionScreenTypes.h"
#include "TransitionScreenMultiplayerSubsystem.generated.h"

// Auto-created alongside UTransitionScreenSubsystem whenever this module is compiled in, but
// deliberately does NOT bind the peer-sync gate unconditionally -- doing so would make a pure
// single-player project's loading screen hang forever the moment this module is present, since
// nobody would ever call NotifyAllPeersReady(). Instead, the gate is bound or cleared PER
// TRANSITION based on FTransitionRequest::bRequiresPeerSync, so a request that leaves it false
// (the default) behaves exactly as if this module didn't exist.
UCLASS()
class TRANSITIONSCREENMULTIPLAYER_API UTransitionScreenMultiplayerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// Call when the server RPCs that every connected peer has finished loading. No-op if the
	// current transition didn't set bRequiresPeerSync (there's nothing bound to notify).
	UFUNCTION(BlueprintCallable, Category = "TransitionScreen")
	void NotifyAllPeersReady();

private:
	UFUNCTION()
	void HandleTransitionBegan(const FTransitionRequest& Request);

	FPeerSyncGate PeerSyncGate;
};
