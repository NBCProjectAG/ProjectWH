#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHRoomGroundDecorationPreset.generated.h"

class UMaterialInterface;
class UStaticMesh;

USTRUCT(BlueprintType)
struct FWHGroundGrassVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass")
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;
};

/** Shared settings for dirt decals and grass in generated dungeon rooms. */
UCLASS(BlueprintType)
class PROJECTWH_API UWHRoomGroundDecorationPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UWHRoomGroundDecorationPreset();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dirt")
	TSoftObjectPtr<UMaterialInterface> DirtDecal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dirt", meta = (ClampMin = "0"))
	int32 PatchCount = 12;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dirt", meta = (ClampMin = "10.0"))
	FVector2D PatchRadius = FVector2D(100.0, 250.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dirt", meta = (ClampMin = "1.0"))
	float DecalProjectionDepth = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grass", meta = (TitleProperty = "Mesh"))
	TArray<FWHGroundGrassVariant> GrassVariants;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grass", meta = (ClampMin = "0"))
	int32 GrassPerPatch = 14;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grass", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrassInnerRadiusFraction = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grass")
	FVector2D GrassScale = FVector2D(0.65, 1.15);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumUpNormal = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0.0"))
	float PortalClearance = 240.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	int32 MaxAttemptsPerPatch = 16;
};
