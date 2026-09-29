#pragma once

#include "CoreMinimal.h"
#include "DungeonContentCategoryType.generated.h"

/** What kind of content a UDungeonContentZoneComponent accepts. */
UENUM(BlueprintType)
enum class EDungeonContentCategoryType : uint8
{
	// Rolled independently the moment the room that owns the zone is placed.
	Monster		UMETA(DisplayName = "Monster"),
	Treasure	UMETA(DisplayName = "Treasure"),
	Trap		UMETA(DisplayName = "Trap"),
	// Picked once across the whole dungeon after every room is placed, up to a fixed count.
	Puzzle			UMETA(DisplayName = "Puzzle"),
	SecretMerchant	UMETA(DisplayName = "Secret Merchant"),
};
