#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonClosingWall.generated.h"

/** Blocks an exit socket that the generator didn't connect to another room. */
UCLASS()
class PCGDUNGEON_API ADungeonClosingWall : public AActor
{
	GENERATED_BODY()

public:
	ADungeonClosingWall();

	// Asset socket for the wall mesh.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> WallMesh;
};
