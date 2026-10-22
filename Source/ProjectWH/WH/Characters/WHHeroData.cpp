#include "WHHeroData.h"
#include "WHHeroSettings.h"
#include "Engine/AssetManager.h"

const FPrimaryAssetType UWHHeroData::PrimaryAssetType(TEXT("WHHeroData"));
const FName UWHHeroData::GameBundle(TEXT("Game"));

FPrimaryAssetId UWHHeroData::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(PrimaryAssetType, GetFName());
}

FPrimaryAssetId UWHHeroData::MakeValidHeroId(const FString& HeroName)
{
	const FPrimaryAssetId HeroId(PrimaryAssetType, FName(*HeroName));
	if (!HeroName.IsEmpty() && UAssetManager::Get().GetPrimaryAssetPath(HeroId).IsValid())
	{
		return HeroId;
	}

	const FPrimaryAssetId DefaultHero = GetDefault<UWHHeroSettings>()->DefaultHero;
	if (!HeroName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHHeroData] Unknown hero '%s'. Using default %s"), *HeroName, *DefaultHero.ToString());
	}
	return DefaultHero;
}
