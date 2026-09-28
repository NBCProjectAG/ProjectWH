#include "Components/DungeonContentZoneComponent.h"

UDungeonContentZoneComponent::UDungeonContentZoneComponent()
{
	// Pure placement marker — no physical presence.
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetHiddenInGame(true);
}
