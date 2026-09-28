#include "WHRunState_Floor.h"
#include "WHRunState_Bonfire.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Characters/WHCharacter.h"

void UWHRunState_Floor::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	const AWHGameMode* GameMode = InGameState->GetWorld()->GetAuthGameMode<AWHGameMode>();
	InGameState->AdvanceFloor(GameMode ? GameMode->GetFloorsPerChapter() : 3);
}

void UWHRunState_Floor::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.bFloorCleared = bFloorCleared;
}

void UWHRunState_Floor::OnBossDefeated(AActor* Boss)
{
	MarkCleared();
}

void UWHRunState_Floor::OnStageCleared()
{
	MarkCleared();
}

void UWHRunState_Floor::MarkCleared()
{
	if (bFloorCleared)
	{
		return;
	}
	bFloorCleared = true;
	GetStateManager()->RefreshCurrentPhasePayload();
}

void UWHRunState_Floor::OnBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire)
{
	// 방에 들어온 것 자체가 클리어 판정 (생존 모드는 방이 처음부터 열려 있다). 관전 중인 사망자는 제외.
	const AWHCharacter* Character = Player ? Cast<AWHCharacter>(Player->GetPawn()) : nullptr;
	if (!Character || Character->IsDead())
	{
		return;
	}

	UWHRunStateManagerComponent* Manager = GetStateManager();
	TransitionTo(UWHRunState_Bonfire::StaticClass());

	// 부활 위치 기준 = 방에 처음 들어온 사람
	if (UWHRunState_Bonfire* BonfireState = Manager ? Cast<UWHRunState_Bonfire>(Manager->GetCurrentStateInstance()) : nullptr)
	{
		BonfireState->BeginRoom(Character, Bonfire);
	}
}

void UWHRunState_Floor::OnPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	TryEndRunOnWipe();
}
