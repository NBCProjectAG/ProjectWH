#include "WHHeroData.h"
#include "WHHeroSettings.h"
#include "Engine/AssetManager.h"

const FPrimaryAssetType UWHHeroData::PrimaryAssetType(TEXT("WHHeroData"));
const FName UWHHeroData::GameBundle(TEXT("Game"));
const FName UWHHeroData::UIBundle(TEXT("UI"));

FPrimaryAssetId UWHHeroData::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(PrimaryAssetType, GetFName());
}

bool UWHHeroData::IsReleasedHero(const FPrimaryAssetId& HeroId)
{
	// 영웅 데이터는 글·소프트 참조뿐이라 작다. 아직 안 올라왔으면 여기서 올린다
	const FSoftObjectPath Path = UAssetManager::Get().GetPrimaryAssetPath(HeroId);
	const UWHHeroData* Hero = Path.IsValid() ? Cast<UWHHeroData>(Path.TryLoad()) : nullptr;
	return Hero && Hero->bReleased;
}

FPrimaryAssetId UWHHeroData::MakeValidHeroId(const FString& HeroName)
{
	const FPrimaryAssetId HeroId(PrimaryAssetType, FName(*HeroName));
	if (!HeroName.IsEmpty() && IsReleasedHero(HeroId))
	{
		return HeroId;
	}

	const FPrimaryAssetId DefaultHero = GetDefault<UWHHeroSettings>()->DefaultHero;
	if (!HeroName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHHeroData] Unknown or unreleased hero '%s'. Using default %s"), *HeroName, *DefaultHero.ToString());
	}
	return DefaultHero;
}
