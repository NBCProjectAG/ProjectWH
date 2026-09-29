#include "WHRoomSpotComponent.h"

UWHRoomSpotComponent::UWHRoomSpotComponent()
{
	SetHiddenInGame(true);
	ArrowSize = 0.5f;
}

TArray<UWHRoomSpotComponent*> UWHRoomSpotComponent::FindSpots(const AActor* Room, EWHRoomSpotType Type)
{
	TArray<UWHRoomSpotComponent*> Spots;
	if (!Room)
	{
		return Spots;
	}

	Room->GetComponents<UWHRoomSpotComponent>(Spots);
	Spots.RemoveAll([Type](const UWHRoomSpotComponent* Spot) { return Spot->SpotType != Type; });
	Spots.Sort([](const UWHRoomSpotComponent& A, const UWHRoomSpotComponent& B) { return A.GetName() < B.GetName(); });
	return Spots;
}
