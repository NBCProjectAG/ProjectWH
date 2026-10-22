#pragma once

#include "CoreMinimal.h"
#include "ITransitionScreenAssetPreloader.h"

struct FStreamableHandle;

// Default ITransitionScreenAssetPreloader: loads each requested primary asset type and asset id via
// the engine's UAssetManager and combines the resulting handles into a single completion callback.
class FDefaultAssetPreloader : public ITransitionScreenAssetPreloader
{
public:
	virtual void PreloadAssets(const FTransitionRequest& Request, FSimpleDelegate OnComplete) override;

private:
	TSharedPtr<FStreamableHandle> ActiveHandle;
};
