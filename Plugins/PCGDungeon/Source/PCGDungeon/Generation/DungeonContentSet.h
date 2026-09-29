#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Generation/Struct/DungeonContentPoolEntryStruct.h"
#include "DungeonContentSet.generated.h"

/**
 * Reusable, weighted catalog of content classes for one category (monsters, treasure, traps...).
 * A low-weight entry works as a rare variant of a common one — e.g. a mimic chest sitting in the
 * same TreasureSet as a normal chest with a much lower Weight needs no special-case code.
 */
UCLASS(BlueprintType)
class PCGDUNGEON_API UDungeonContentSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	TArray<FDungeonContentPoolEntryStruct> Entries;

	// Weighted-random pick among Entries. Returns nullptr if Entries is empty or all weights are invalid.
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	TSubclassOf<AActor> PickRandomContentClass(const FRandomStream& RandomStream) const;
};
