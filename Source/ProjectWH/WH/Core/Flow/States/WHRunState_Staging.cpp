#include "WHRunState_Staging.h"
#include "WHRunState_Exploration.h"

void UWHRunState_Staging::OnAllPlayersLoaded()
{
	TransitionTo(UWHRunState_Exploration::StaticClass());
}
