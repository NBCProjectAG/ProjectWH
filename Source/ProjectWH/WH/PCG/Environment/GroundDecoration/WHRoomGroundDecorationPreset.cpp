#include "WHRoomGroundDecorationPreset.h"

UWHRoomGroundDecorationPreset::UWHRoomGroundDecorationPreset()
{
	DirtDecal = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/FantasyBundle/Materials/MI_GroundDirt01_Decal01.MI_GroundDirt01_Decal01")));
	FWHGroundGrassVariant First;
	First.Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/FantasyBundle/Meshes/SM_Grass01.SM_Grass01")));
	GrassVariants.Add(First);
	FWHGroundGrassVariant Second;
	Second.Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/FantasyBundle/Meshes/SM_Grass02.SM_Grass02")));
	GrassVariants.Add(Second);
	FWHGroundGrassVariant Third;
	Third.Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/FantasyBundle/Meshes/SM_Grass03.SM_Grass03")));
	GrassVariants.Add(Third);
}
