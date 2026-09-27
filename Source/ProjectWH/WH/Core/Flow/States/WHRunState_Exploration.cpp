#include "WHRunState_Exploration.h"
#include "WHRunState_BossFight.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"

void UWHRunState_Exploration::OnUpdateState(float DeltaTime)
{
	// 진입 이벤트 시점만이 아니라 매 틱 확인 — 포탈 밖에 있던 파티원이 죽거나 나가도 남은 인원으로 출발한다
	if (!bStageCleared || EnteredPlayers.Num() == 0)
	{
		return;
	}

	const TArray<APlayerState*> AlivePlayers = GetAlivePlayers();
	if (AlivePlayers.Num() == 0)
	{
		return;
	}

	for (APlayerState* AlivePlayer : AlivePlayers)
	{
		if (!EnteredPlayers.Contains(AlivePlayer))
		{
			return;
		}
	}

	TransitionTo(UWHRunState_BossFight::StaticClass());
}

void UWHRunState_Exploration::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	FillReadyPlayers(EnteredPlayers, OutPayload);
}

void UWHRunState_Exploration::OnStageCleared()
{
	bStageCleared = true;
}

void UWHRunState_Exploration::OnPortalEntered(APlayerState* Player)
{
	if (!bStageCleared || !Player || EnteredPlayers.Contains(Player))
	{
		return;
	}

	EnteredPlayers.Add(Player);
	GetStateManager()->RefreshCurrentPhasePayload();
}

void UWHRunState_Exploration::OnPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	TryEndRunOnWipe();
}
