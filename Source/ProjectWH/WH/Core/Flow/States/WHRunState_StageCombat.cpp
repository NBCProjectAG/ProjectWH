#include "WHRunState_StageCombat.h"
#include "WHRunState_RunResult.h"

void UWHRunState_StageCombat::OnStageCleared()
{
	TransitionTo(UWHRunState_RunResult::StaticClass());
}

void UWHRunState_StageCombat::OnPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	TryEndRunOnWipe();
}
