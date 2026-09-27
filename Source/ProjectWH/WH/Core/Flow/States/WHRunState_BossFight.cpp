#include "WHRunState_BossFight.h"
#include "WHRunState_AugmentSelect.h"

void UWHRunState_BossFight::OnBossDefeated(AActor* Boss)
{
	TransitionTo(UWHRunState_AugmentSelect::StaticClass());
}

void UWHRunState_BossFight::OnPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	TryEndRunOnWipe();
}
