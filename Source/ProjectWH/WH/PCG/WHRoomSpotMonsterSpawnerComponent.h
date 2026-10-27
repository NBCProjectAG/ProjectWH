#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRoomSpotMonsterSpawnerComponent.generated.h"

class UWHRoomComponent;
class UWHMonsterSpawnSpotComponent;

/** Spawns one configured monster at each matching spot when the room starts or a room actor calls StartSpawning. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomSpotMonsterSpawnerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRoomSpotMonsterSpawnerComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spot Spawner")
	bool bSpawnOnRoomStart = true;

	/** Keep Kill All Monsters active while an external actor or room choice has not yet started this spawner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spot Spawner")
	bool bBlockRoomClearUntilStarted = true;

	/** Zero: start directly or on room start. Positive: can also be started by a matching room choice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spot Spawner", meta = (ClampMin = "0"))
	int32 SpawnerNumber = 0;

	/** Only spots with this group are used. None uses ungrouped spots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spot Spawner")
	FName SpawnGroup = NAME_None;

	/** Server: spawn the configured monsters once while the room is active. Returns the number spawned. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spot Spawner")
	int32 StartSpawning();

	bool CanStartSpawning() const;
	bool HasPendingActivation() const;
	int32 GetSpawnerNumber() const { return SpawnerNumber; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	TArray<UWHMonsterSpawnSpotComponent*> GetEligibleSpots() const;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	bool bHasStarted = false;
};
