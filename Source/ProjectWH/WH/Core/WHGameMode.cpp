#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"
#include "Flow/WHRunStateManagerComponent.h"

AWHGameMode::AWHGameMode()
{
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}

void AWHGameMode::ChangeRunPhase(TSubclassOf<UWHRunStateBase> NewPhaseStateClass)
{
	if (AWHGameState* WHGameState = GetGameState<AWHGameState>())
	{
		if (UWHRunStateManagerComponent* Manager = WHGameState->GetRunStateManagerComponent())
		{
			Manager->ChangeState(NewPhaseStateClass);
		}
	}
}
