#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonContentZoneComponent.generated.h"

/**
 * Marks a region inside a room where the generator may place content (monsters, treasure, traps,
 * puzzles, a secret merchant...). Place one as a child component in the room Blueprint, sized to
 * the area content is allowed to appear in, and set Category to what it accepts. A room can have
 * several zones for different categories or areas.
 */
UCLASS(ClassGroup = "Dungeon", meta = (BlueprintSpawnableComponent))
class PCGDUNGEON_API UDungeonContentZoneComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UDungeonContentZoneComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	EDungeonContentCategoryType Category = EDungeonContentCategoryType::Monster;
};
