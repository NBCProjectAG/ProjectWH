#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rooms/Struct/DungeonRoomDimensionsStruct.h"
#include "Rooms/Enum/DungeonRoomSideType.h"
#include "Rooms/Enum/DungeonContentCategoryType.h"
#include "DungeonRoomBase.generated.h"

class UBoxComponent;
class UDungeonExitPointComponent;
class UDungeonContentZoneComponent;

/**
 * Functional skeleton for a dungeon room. Set RoomDimensions and ExitSides and the exit sockets +
 * overlap volume place themselves — no manual transform entry. The only thing left for a room
 * Blueprint to do is attach the actual mesh(es) under MeshAnchor and size them to match RoomDimensions.
 */
UCLASS(Abstract)
class PCGDUNGEON_API ADungeonRoomBase : public AActor
{
	GENERATED_BODY()

public:
	ADungeonRoomBase();

	// The room's footprint. Changing this live-updates the exit sockets and overlap volume.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Layout")
	FDungeonRoomDimensionsStruct RoomDimensions;

	// Which sides of the footprint have a connectable exit. Position and outward-facing rotation
	// are computed from RoomDimensions — pick sides, don't type transforms.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Layout")
	TArray<EDungeonRoomSideType> ExitSides = { EDungeonRoomSideType::Back, EDungeonRoomSideType::Front };

	// Disable in special room Blueprints to leave Monster zones available for room-driven spawning.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dungeon|Content")
	bool bSpawnMonstersDuringGeneration = true;

	// Attach point for the room's mesh(es) — the "asset socket" a room Blueprint fills in.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<USceneComponent> MeshAnchor;

	// Gameplay overlap volume (room entry/player queries), auto-sized from RoomDimensions.
	// Placement uses the generator's grid instead; do not remove this gameplay component.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<UBoxComponent> OverlapVolume;

	/** Author this box in each room BP to cover its complete footprint. Portal graph placement uses it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dungeon|Portal")
	TObjectPtr<UBoxComponent> RoomBounds;

	/** Enable to set RoomBounds manually in the BP; otherwise it follows RoomDimensions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dungeon|Portal")
	bool bUseCustomRoomBounds = false;

	virtual void OnConstruction(const FTransform& Transform) override;

	// Exit sockets this room generated from ExitSides (not just any UDungeonExitPointComponent on
	// the actor — a stray one manually added in the editor is not returned).
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	TArray<UDungeonExitPointComponent*> GetExitPoints() const;

	// Rooms/actors currently overlapping this room's footprint (excluding itself).
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	TArray<AActor*> GetOverlappingRooms() const;

	// Content zones on this room matching Category. Unlike exit points, these are hand-placed by
	// the room Blueprint author, not auto-generated — a plain component scan is correct here.
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	TArray<UDungeonContentZoneComponent*> GetContentZones(EDungeonContentCategoryType Category) const;

private:
	void RebuildExitPoints();
	void RebuildOverlapVolume();
	FTransform ComputeSideTransform(EDungeonRoomSideType Side) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDungeonExitPointComponent>> GeneratedExitPoints;
};
