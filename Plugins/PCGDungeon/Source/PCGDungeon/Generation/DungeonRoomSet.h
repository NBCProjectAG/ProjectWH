#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Generation/Struct/DungeonRoomPoolEntryStruct.h"
#include "DungeonRoomSet.generated.h"

/**
 * Reusable catalog of room types a DungeonGenerator can draw from. Swapping the asset assigned to
 * a generator (e.g. a "corridors-heavy" set vs a "branchy" set) changes the dungeon's shape without
 * touching the generator itself.
 */
UCLASS(BlueprintType)
class PCGDUNGEON_API UDungeonRoomSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	TArray<FDungeonRoomPoolEntryStruct> Rooms;

	// Weighted-random pick among Rooms. Returns nullptr if Rooms is empty or all weights are invalid.
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	TSubclassOf<ADungeonRoomBase> PickRandomRoomClass(const FRandomStream& RandomStream) const;
};
