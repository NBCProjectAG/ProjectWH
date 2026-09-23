#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManagerTypes.h"

// Pure C++ interface (not a UObject) so the subsystem can own it as a swappable TUniquePtr.
// Default implementation (FDefaultAssetPreloader) uses UAssetManager::LoadPrimaryAssetsWithType.
// Projects with a custom asset manager can implement this instead and hand it to the subsystem.
class TRANSITIONSCREENCORE_API ITransitionScreenAssetPreloader
{
public:
	virtual ~ITransitionScreenAssetPreloader() = default;

	// Must call OnComplete exactly once, synchronously if AssetTypes is empty, asynchronously otherwise.
	virtual void PreloadAssets(const TArray<FPrimaryAssetType>& AssetTypes, FSimpleDelegate OnComplete) = 0;
};
