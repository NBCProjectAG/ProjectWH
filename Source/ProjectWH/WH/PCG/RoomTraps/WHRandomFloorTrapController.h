#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHRandomFloorTrapController.generated.h"

class AWHContinuousFloorTrap;
class UWHRoomComponent;

UENUM(BlueprintType)
enum class EWHRandomFloorTrapStartTrigger : uint8
{
	CombatStarted UMETA(DisplayName = "Combat Started"),
	SpawnerGroupSelected UMETA(DisplayName = "Spawner Group Selected"),
	Manual UMETA(DisplayName = "Manual")
};

/** Starts preplaced floor traps in a random, cumulative order while the owning room is active. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRandomFloorTrapController : public AActor
{
	GENERATED_BODY()

public:
	AWHRandomFloorTrapController();

	/** Server: starts the sequence when the room is active. Also used by Manual trigger mode. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap|Sequence")
	void StartSequence();

	/** Server: cancels pending activations and stops traps selected by this controller. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap|Sequence")
	void StopSequence();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence")
	EWHRandomFloorTrapStartTrigger StartTrigger = EWHRandomFloorTrapStartTrigger::CombatStarted;

	/** Used only for Spawner Group Selected. Must match the room's choice/spawner number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence",
		meta = (ClampMin = "1", EditCondition = "StartTrigger == EWHRandomFloorTrapStartTrigger::SpawnerGroupSelected"))
	int32 SpawnerGroupNumber = 1;

	/** Optional tag on the room BP's floor-trap Child Actor Components. None uses all floor traps in the room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence")
	FName CandidateComponentTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence|Timing", meta = (ClampMin = "0.0"))
	float FirstActivationDelay = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence|Timing", meta = (ClampMin = "0.05"))
	float ActivationInterval = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence|Timing", meta = (ClampMin = "1"))
	int32 TrapsPerStep = 1;

	/** 0 selects every candidate eventually. Traps in their warning phase count toward this limit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Sequence|Timing", meta = (ClampMin = "0"))
	int32 MaxActiveTraps = 0;

	/** Only for independently placed controllers. A Child Actor finds its parent room automatically. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Trap|Sequence")
	TObjectPtr<AActor> RoomActorOverride;

private:
	void BindToRoom(UWHRoomComponent* Room);
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleCombatStarted(UWHRoomComponent* Room);
	void HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber);
	void ActivateStep();
	void CollectCandidates();

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	TArray<TWeakObjectPtr<AWHContinuousFloorTrap>> AvailableTraps;
	TArray<TWeakObjectPtr<AWHContinuousFloorTrap>> ActivatedTraps;
	FTimerHandle ActivationTimerHandle;
	bool bSequenceRunning = false;
};
