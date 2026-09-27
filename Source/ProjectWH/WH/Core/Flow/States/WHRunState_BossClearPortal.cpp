#include "WHRunState_BossClearPortal.h"
#include "WHRunState_Cutscene.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"

void UWHRunState_BossClearPortal::OnUpdateState(float DeltaTime)
{
	if (EnteredPlayers.Num() == 0)
	{
		return;
	}

	if (GetServerTimeSeconds() >= EndTimeSeconds)
	{
		TransitionTo(UWHRunState_Cutscene::StaticClass());
		return;
	}

	const TArray<APlayerState*> AlivePlayers = GetAlivePlayers();
	for (APlayerState* AlivePlayer : AlivePlayers)
	{
		if (!EnteredPlayers.Contains(AlivePlayer))
		{
			return;
		}
	}

	if (AlivePlayers.Num() > 0)
	{
		TransitionTo(UWHRunState_Cutscene::StaticClass());
	}
}

void UWHRunState_BossClearPortal::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.PhaseEndTimeSeconds = EndTimeSeconds;
	FillReadyPlayers(EnteredPlayers, OutPayload);
}

void UWHRunState_BossClearPortal::OnPortalEntered(APlayerState* Player)
{
	if (!Player || EnteredPlayers.Contains(Player))
	{
		return;
	}

	// 첫 진입자가 카운트다운 시작
	if (EnteredPlayers.Num() == 0)
	{
		EndTimeSeconds = GetServerTimeSeconds() + CountdownSeconds;
	}

	EnteredPlayers.Add(Player);
	GetStateManager()->RefreshCurrentPhasePayload();
}
