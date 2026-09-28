#include "WHGameState.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "Net/UnrealNetwork.h"

AWHGameState::AWHGameState()
{
	RunStateManagerComponent = CreateDefaultSubobject<UWHRunStateManagerComponent>(TEXT("RunStateManagerComponent"));
}

void AWHGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWHGameState, CurrentFloor);
	DOREPLIFETIME(AWHGameState, CurrentFloorMode);
}

void AWHGameState::AdvanceFloor(int32 FloorsPerChapter)
{
	if (!HasAuthority())
	{
		return;
	}

	++CurrentFloor;

	// 일반 모드가 늘어나면 여기 후보에 추가한다
	static const EWHFloorModeType NormalModes[] = { EWHFloorModeType::Annihilation, EWHFloorModeType::Survival };
	const bool bChapterLastFloor = FloorsPerChapter > 0 && CurrentFloor % FloorsPerChapter == 0;
	CurrentFloorMode = bChapterLastFloor ? EWHFloorModeType::Duel : NormalModes[FMath::RandRange(0, UE_ARRAY_COUNT(NormalModes) - 1)];

	UE_LOG(LogTemp, Log, TEXT("[WHGameState] Floor %d (%s)"), CurrentFloor, *UEnum::GetValueAsString(CurrentFloorMode));
}
