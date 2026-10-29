#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "WHRoomSpawnerScheduleComponent.generated.h"

class UWHRoomComponent;
class UWHRoomMonsterSpawnerComponent;

/** One existing room spawner and the delay before it starts. Equal delays start together. */
USTRUCT(BlueprintType)
struct FWHRoomSpawnerScheduleEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner Schedule")
	FName SpawnerComponentName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner Schedule", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelaySeconds = 0.f;
};

/** Starts room spawners on a schedule. Each spawner owns its own repeat count and placement. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent, DisplayName = "WH Room Spawner Schedule"))
class PROJECTWH_API UWHRoomSpawnerScheduleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRoomSpawnerScheduleComponent();

	/** Start when the room becomes Active. Turn off when a room gimmick calls StartSchedule. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner Schedule")
	bool bStartWithRoom = true;

	/** Keep Kill All waiting while this schedule has not started or has future starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner Schedule")
	bool bBlockKillAllUntilAllStarted = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner Schedule")
	TArray<FWHRoomSpawnerScheduleEntry> SpawnSchedule;

	/** Server: start the schedule once while the room is Active. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spawner Schedule")
	bool StartSchedule();

	/** Server: cancel future starts and stop only spawners started by this schedule. Existing monsters remain. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spawner Schedule")
	void StopSchedule();

	/** True while this room should wait for a future scheduled start. */
	UFUNCTION(BlueprintPure, Category = "WH|Spawner Schedule")
	bool HasPendingScheduledStarts() const;

	UFUNCTION(BlueprintPure, Category = "WH|Spawner Schedule")
	int32 GetPendingStartCount() const { return bStopped ? 0 : (bStarted ? PendingStartCount : SpawnSchedule.Num()); }

	UFUNCTION(BlueprintPure, Category = "WH|Spawner Schedule")
	bool IsScheduleStarted() const { return bStarted; }

	UFUNCTION(BlueprintPure, Category = "WH|Spawner Schedule")
	bool IsScheduleStopped() const { return bStopped; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	bool ResolveSchedule();
	void StartEntry(int32 Index);

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	TArray<TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>> ResolvedSpawners;
	TArray<TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>> StartedSpawners;
	TArray<FTimerHandle> StartTimerHandles;
	int32 PendingStartCount = 0;
	bool bStarted = false;
	bool bStopped = false;
};
