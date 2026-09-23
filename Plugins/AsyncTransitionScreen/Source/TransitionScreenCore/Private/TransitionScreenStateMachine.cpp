#include "TransitionScreenStateMachine.h"

DEFINE_LOG_CATEGORY(LogTransitionScreen);

void FTransitionScreenStateMachine::Begin()
{
	ResetTransitionState();
	SetState(ETransitionScreenStateType::WaitingPreload);
}

void FTransitionScreenStateMachine::ResetTransitionState()
{
	bAssetsReady = false;
	bLevelReady = false;
	bControllerReady = false;
	bWarmupComplete = false;
	bHideDelayElapsed = false;
	bLocalReadyBroadcast = false;
	CurrentState = ETransitionScreenStateType::Idle;
}

void FTransitionScreenStateMachine::Evaluate()
{
	// Sequential if-chain, not a switch: a satisfied step falls through (no return) into the
	// next check so several already-satisfied steps can cascade in one Evaluate() call. Keep
	// this order in sync with the physical transition order — do not reorder.

	if (CurrentState == ETransitionScreenStateType::WaitingPreload)
	{
		if (!(bAssetsReady && bLevelReady))
		{
			return;
		}
		SetState(ETransitionScreenStateType::WaitingController);
	}

	if (CurrentState == ETransitionScreenStateType::WaitingController)
	{
		if (!bControllerReady)
		{
			return;
		}
		SetState(ETransitionScreenStateType::WaitingWarmup);
	}

	if (CurrentState == ETransitionScreenStateType::WaitingWarmup)
	{
		if (!bWarmupComplete)
		{
			return;
		}
		if (!bLocalReadyBroadcast)
		{
			bLocalReadyBroadcast = true;
			OnLocalReady.Broadcast();
		}
		if (ExtraGateBeforeHideDelay.IsBound() && !ExtraGateBeforeHideDelay.Execute())
		{
			return;
		}
		SetState(ETransitionScreenStateType::WaitingHideDelay);
	}

	if (CurrentState == ETransitionScreenStateType::WaitingHideDelay)
	{
		if (!bHideDelayElapsed)
		{
			return;
		}
		SetState(ETransitionScreenStateType::Hidden);
	}
}

void FTransitionScreenStateMachine::NotifyAssetsReady()
{
	bAssetsReady = true;
	Evaluate();
}

void FTransitionScreenStateMachine::NotifyLevelReady()
{
	bLevelReady = true;
	Evaluate();
}

void FTransitionScreenStateMachine::NotifyControllerReady()
{
	bControllerReady = true;
	Evaluate();
}

void FTransitionScreenStateMachine::NotifyWarmupComplete()
{
	bWarmupComplete = true;
	Evaluate();
}

void FTransitionScreenStateMachine::NotifyHideDelayElapsed()
{
	bHideDelayElapsed = true;
	Evaluate();
}

void FTransitionScreenStateMachine::SetState(ETransitionScreenStateType NewState)
{
	if (NewState == CurrentState)
	{
		return;
	}

	const ETransitionScreenStateType OldState = CurrentState;
	CurrentState = NewState;

	UE_LOG(LogTransitionScreen, Log, TEXT("TransitionScreen state: %s -> %s"),
		*UEnum::GetValueAsString(OldState), *UEnum::GetValueAsString(NewState));

	OnStateChanged.Broadcast(OldState, NewState);

	// These states need a real timer/ticker started by the adapter (Subsystem) before they can
	// advance further (WaitingPreload's timer is a safety-timeout watchdog, not something it
	// waits on to progress -- see UTransitionScreenSubsystem::StartPreloadTimeoutTicker). Hidden
	// is the only state driven purely by external Notify*() calls with no adapter timer.
	if (NewState == ETransitionScreenStateType::WaitingPreload ||
		NewState == ETransitionScreenStateType::WaitingController ||
		NewState == ETransitionScreenStateType::WaitingWarmup ||
		NewState == ETransitionScreenStateType::WaitingHideDelay)
	{
		OnTimerRequested.Broadcast(NewState);
	}
}
