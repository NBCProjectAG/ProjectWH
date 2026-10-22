#pragma once

#include "CoreMinimal.h"
#include "TransitionScreenTypes.h"

// Pure C++ interface (not a UObject) so the subsystem can own it as a swappable TUniquePtr.
// Default implementation (FDefaultAssetPreloader) uses UAssetManager to load the request's
// AssetTypesToPreload / AssetIdsToPreload with its PreloadBundles.
// Projects with a custom asset manager can implement this instead and hand it to the subsystem.
class TRANSITIONSCREENCORE_API ITransitionScreenAssetPreloader
{
public:
	virtual ~ITransitionScreenAssetPreloader() = default;

	// Must call OnComplete exactly once, synchronously if the request has nothing to preload, asynchronously otherwise.
	virtual void PreloadAssets(const FTransitionRequest& Request, FSimpleDelegate OnComplete) = 0;
};
