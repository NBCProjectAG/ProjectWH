#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rooms/DungeonRoomPlacementListener.h"
#include "WHRoomGroundDecorationComponent.generated.h"

class UWHRoomGroundDecorationPreset;
class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UHierarchicalInstancedStaticMeshComponent;

/** Add to a room BP; tag each eligible floor mesh component DecorFloor. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomGroundDecorationComponent : public UActorComponent, public IDungeonRoomPlacementListener
{
	GENERATED_BODY()

public:
	UWHRoomGroundDecorationComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ground Decoration")
	TObjectPtr<UWHRoomGroundDecorationPreset> Preset;

	/** Used by the Details panel preview button only. Runtime uses dungeon seed and node id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ground Decoration|Preview")
	int32 PreviewSeed = 1;

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Ground Decoration|Preview")
	void PreviewDecoration();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Ground Decoration|Preview")
	void ClearDecoration();

	virtual void OnDungeonRoomPlaced_Implementation(int32 DungeonSeed, int32 RoomId) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION()
	void OnRep_DecorationSeed();

	UPROPERTY(ReplicatedUsing = OnRep_DecorationSeed)
	int32 DecorationSeed = INDEX_NONE;

private:
	void GenerateDecoration(int32 Seed);
	bool TraceFloor(UStaticMeshComponent* Floor, const FVector2D& XY, FHitResult& Hit) const;
	bool IsClear(const FVector& Point, float Clearance) const;
};
