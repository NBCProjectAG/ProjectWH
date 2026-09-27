#include "WHRunState_Cutscene.h"
#include "WHRunState_StageCombat.h"

void UWHRunState_Cutscene::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	FallbackEndTimeSeconds = GetServerTimeSeconds() + MaxDurationSeconds;
}

void UWHRunState_Cutscene::OnUpdateState(float DeltaTime)
{
	if (GetServerTimeSeconds() >= FallbackEndTimeSeconds)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRunState_Cutscene] No NotifyCutsceneFinished within %.0fs, advancing anyway"), MaxDurationSeconds);
		TransitionTo(UWHRunState_StageCombat::StaticClass());
	}
}

void UWHRunState_Cutscene::OnCutsceneFinished()
{
	TransitionTo(UWHRunState_StageCombat::StaticClass());
}
