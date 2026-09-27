#include "WHRunStateBase.h"
#include "WHRunStateManagerComponent.h"
#include "../WHGameState.h"
#include "States/WHRunState_RunResult.h"
#include "WH/Characters/WHCharacter.h"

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

void UWHRunStateBase::TransitionTo(TSubclassOf<UWHRunStateBase> NextStateClass)
{
	if (UWHRunStateManagerComponent* Manager = GetStateManager())
	{
		Manager->ChangeState(NextStateClass);
	}
}

float UWHRunStateBase::GetServerTimeSeconds() const
{
	const AWHGameState* GS = GetGameState();
	return GS ? static_cast<float>(GS->GetServerWorldTimeSeconds()) : 0.0f;
}

TArray<APlayerState*> UWHRunStateBase::GetAlivePlayers() const
{
	TArray<APlayerState*> AlivePlayers;
	if (const AWHGameState* GS = GetGameState())
	{
		for (APlayerState* PS : GS->PlayerArray)
		{
			const AWHCharacter* Character = PS ? Cast<AWHCharacter>(PS->GetPawn()) : nullptr;
			if (Character && !Character->IsDead())
			{
				AlivePlayers.Add(PS);
			}
		}
	}
	return AlivePlayers;
}

bool UWHRunStateBase::TryEndRunOnWipe()
{
	if (GetAlivePlayers().Num() > 0)
	{
		return false;
	}

	TransitionTo(UWHRunState_RunResult::StaticClass());
	return true;
}

void UWHRunStateBase::FillReadyPlayers(const TSet<TWeakObjectPtr<APlayerState>>& Players, FWHRunPhasePayloadStruct& OutPayload)
{
	OutPayload.ReadyPlayers.Reset();
	for (const TWeakObjectPtr<APlayerState>& Player : Players)
	{
		if (Player.IsValid())
		{
			FWHRunReadyEntryStruct& Entry = OutPayload.ReadyPlayers.AddDefaulted_GetRef();
			Entry.ReadyPlayer = Player.Get();
		}
	}
}
