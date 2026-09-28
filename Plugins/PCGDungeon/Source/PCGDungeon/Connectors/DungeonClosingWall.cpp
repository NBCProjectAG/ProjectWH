#include "Connectors/DungeonClosingWall.h"

ADungeonClosingWall::ADungeonClosingWall()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	WallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WallMesh"));
	SetRootComponent(WallMesh);
}
