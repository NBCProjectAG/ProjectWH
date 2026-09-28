#include "WHRunState_Staging.h"
#include "WHRunState_Floor.h"

void UWHRunState_Staging::OnAllPlayersLoaded()
{
	TransitionTo(UWHRunState_Floor::StaticClass());
}
