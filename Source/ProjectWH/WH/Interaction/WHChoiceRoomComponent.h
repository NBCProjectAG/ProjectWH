#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "WHChoiceRoom.h"
#include "WHChoiceRoomComponent.generated.h"

class AWHTreasureChest;
class UChildActorComponent;
class USceneComponent;

/** References components inside the same room Blueprint. */
USTRUCT(BlueprintType)
struct FWHChoiceRoomSlotStruct
{
	GENERATED_BODY()

	/** Name of a ChildActorComponent whose class derives from AWHChoiceRoomDoor. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room")
	FName DoorComponentName = NAME_None;

	/** Existing room spawner group for the clear or treasure role. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room", meta = (ClampMin = "1"))
	int32 RegularSpawnerNumber = 0;

	/** Existing room spawner group for the monster-heavy role. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room", meta = (ClampMin = "1"))
	int32 MonsterSpawnerNumber = 0;

	UPROPERTY(EditAnywhere, Category = "WH|Choice Room")
	FName ButtonSpawnPointName = NAME_None;

	UPROPERTY(EditAnywhere, Category = "WH|Choice Room")
	FName ChestSpawnPointName = NAME_None;

	/** Optional fixed portal location. Leave empty to place it in front of the spawned button. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room")
	FName PortalSpawnPointName = NAME_None;
};

/** Attach to the one Blueprint containing all three doors and rooms. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHChoiceRoomComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHChoiceRoomComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void OpenRoom(int32 SlotIndex);
	bool CanCompleteRoom(int32 SlotIndex) const;
	bool CompleteRoom(int32 SlotIndex);
	/** Server: number of doors opened so far (for the objective panel). */
	int32 GetOpenedRoomCount() const;
	int32 GetRoomCount() const { return Rooms.Num(); }

protected:
	/** Exactly three entries, in physical room order. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room")
	TArray<FWHChoiceRoomSlotStruct> Rooms;

	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Spawns")
	TSubclassOf<AWHTreasureChest> TreasureChestClass;
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Spawns")
	TSubclassOf<AWHChoiceRoomButton> ClearButtonClass;
	/** Spacing when the portal graph has two outgoing connections. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Portal", meta = (ClampMin = "0.0"))
	float PortalSpacing = 250.f;
	/** Used when Portal Spawn Point Name is empty. +X is the button's forward direction. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Portal")
	FTransform PortalRelativeToButton = FTransform(FQuat::Identity, FVector(200.f, 0.f, 0.f));
private:
	void HandleRoomInitialized(class UWHRoomComponent* RoomComponent);
	void CheckSelectedRoomClear();
	bool StartSpawnerGroup(int32 SpawnerNumber);
	bool PlaceExistingPortals(const FTransform& PortalTransform);
	UActorComponent* ResolveNamedComponent(FName ComponentName) const;
	USceneComponent* ResolvePoint(FName ComponentName) const;
	AWHChoiceRoomDoor* ResolveDoor(const FWHChoiceRoomSlotStruct& Slot) const;
	void TrackSpawnedActor(AActor* Actor) const;
	TArray<EWHChoiceRoomType> AssignedTypes;
	TArray<bool> OpenedRooms;
	int32 SelectedSlot = INDEX_NONE;
	int32 ActiveSpawnerNumber = 0;
	bool bExitPortalsPlaced = false;
	TWeakObjectPtr<AWHChoiceRoomButton> ActiveClearButton;
	TWeakObjectPtr<class UWHRoomComponent> ParentRoom;
	FTimerHandle ClearCheckTimer;
};
