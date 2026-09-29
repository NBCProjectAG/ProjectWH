#pragma once

#include "CoreMinimal.h"
#include "DungeonContentPoolEntryStruct.generated.h"

/** One entry in a UDungeonContentSet: a content class and how often it should be picked relative to the others. */
USTRUCT(BlueprintType)
struct FDungeonContentPoolEntryStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	TSubclassOf<AActor> ContentClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon", meta = (ClampMin = "1"))
	int32 Weight = 1;
};
