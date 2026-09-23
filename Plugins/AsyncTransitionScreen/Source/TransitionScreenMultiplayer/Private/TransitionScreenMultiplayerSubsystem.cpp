#include "TransitionScreenMultiplayerSubsystem.h"
#include "TransitionScreenSubsystem.h"
#include "Engine/GameInstance.h"

void UTransitionScreenMultiplayerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UTransitionScreenSubsystem>();

	if (UTransitionScreenSubsystem* CoreSubsystem = GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>())
	{
		CoreSubsystem->OnTransitionBegan.AddDynamic(this, &UTransitionScreenMultiplayerSubsystem::HandleTransitionBegan);
	}
}

void UTransitionScreenMultiplayerSubsystem::NotifyAllPeersReady()
{
	PeerSyncGate.NotifyAllPeersReady();

	// Flipping the gate's own bool doesn't make the state machine look at it again on its own --
	// it only re-checks ExtraGateBeforeHideDelay in response to a Notify*() call. If we're
	// currently sitting in WaitingWarmup waiting on this exact gate, this is what unsticks it.
	if (UTransitionScreenSubsystem* CoreSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>() : nullptr)
	{
		CoreSubsystem->ReevaluatePendingGate();
	}
}

void UTransitionScreenMultiplayerSubsystem::HandleTransitionBegan(const FTransitionRequest& Request)
{
	PeerSyncGate.Reset();

	UTransitionScreenSubsystem* CoreSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>() : nullptr;
	if (!CoreSubsystem)
	{
		return;
	}

	// Bind only for requests that opted in; a request that leaves bRequiresPeerSync false (the
	// default) explicitly clears the gate so Evaluate() skips it entirely, same as if this module
	// weren't loaded at all.
	CoreSubsystem->SetExtraGate(Request.bRequiresPeerSync
		? FTransitionScreenStateMachine::FExtraGateDelegate::CreateRaw(&PeerSyncGate, &FPeerSyncGate::IsReady)
		: FTransitionScreenStateMachine::FExtraGateDelegate());
}
