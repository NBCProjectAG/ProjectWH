#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "WHMonsterSpawnSpotComponent.generated.h"

class AWHMonsterCharacterBase;

/** One fixed monster position in a room BP. The arrow points in the monster's facing direction. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterSpawnSpotComponent : public UArrowComponent
{
	GENERATED_BODY()

public:
	UWHMonsterSpawnSpotComponent();

	/** One monster is spawned from this class when its fixed spawner starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster Spawn")
	TSubclassOf<AWHMonsterCharacterBase> MonsterClass;

	/** None belongs to every fixed spawner without a group. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster Spawn")
	FName SpawnGroup = NAME_None;
};
