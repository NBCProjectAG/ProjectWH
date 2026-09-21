#include "WHRunStateBase.h"
#include "WHRunStateManagerComponent.h"
#include "../WHGameState.h"

UWHRunStateBase::UWHRunStateBase()
{
}

void UWHRunStateBase::OnEnterState(AWHGameState* InGameState)
{
	GameState = InGameState;
}

void UWHRunStateBase::OnUpdateState(float DeltaTime)
{
}

void UWHRunStateBase::OnExitState()
{
	GameState.Reset();
}

AWHGameState* UWHRunStateBase::GetGameState() const
{
	return GameState.Get();
}

UWHRunStateManagerComponent* UWHRunStateBase::GetStateManager() const
{
	if (AWHGameState* GS = GetGameState())
	{
		return GS->GetRunStateManagerComponent();
	}
	return nullptr;
}
