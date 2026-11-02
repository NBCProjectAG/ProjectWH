#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "DungeonPortalPointComponent.generated.h"

/** Place one or two of these in a room BP. Slot 0/1 selects the outgoing portal position. */
UCLASS(ClassGroup=(Dungeon), meta=(BlueprintSpawnableComponent))
class PCGDUNGEON_API UDungeonPortalPointComponent : public UArrowComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dungeon|Portal", meta=(ClampMin="0", ClampMax="1"))
	int32 Slot = 0;
};
