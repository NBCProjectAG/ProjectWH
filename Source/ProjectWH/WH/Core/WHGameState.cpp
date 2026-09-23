#include "WHGameState.h"
#include "Flow/WHRunStateManagerComponent.h"

AWHGameState::AWHGameState()
{
	RunStateManagerComponent = CreateDefaultSubobject<UWHRunStateManagerComponent>(TEXT("RunStateManagerComponent"));
}
