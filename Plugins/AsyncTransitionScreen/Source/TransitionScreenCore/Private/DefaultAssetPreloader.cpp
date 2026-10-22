#include "DefaultAssetPreloader.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

void FDefaultAssetPreloader::PreloadAssets(const FTransitionRequest& Request, FSimpleDelegate OnComplete)
{
	if (Request.AssetTypesToPreload.Num() == 0 && Request.AssetIdsToPreload.Num() == 0)
	{
		OnComplete.ExecuteIfBound();
		return;
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	TArray<TSharedPtr<FStreamableHandle>> Handles;
	Handles.Reserve(Request.AssetTypesToPreload.Num() + 1);

	for (const FPrimaryAssetType& AssetType : Request.AssetTypesToPreload)
	{
		if (TSharedPtr<FStreamableHandle> Handle = AssetManager.LoadPrimaryAssetsWithType(AssetType, Request.PreloadBundles))
		{
			Handles.Add(Handle);
		}
	}

	if (Request.AssetIdsToPreload.Num() > 0)
	{
		if (TSharedPtr<FStreamableHandle> Handle = AssetManager.LoadPrimaryAssets(Request.AssetIdsToPreload, Request.PreloadBundles))
		{
			Handles.Add(Handle);
		}
	}

	if (Handles.Num() == 0)
	{
		OnComplete.ExecuteIfBound();
		return;
	}

	ActiveHandle = AssetManager.GetStreamableManager().CreateCombinedHandle(Handles);
	const bool bBound = ActiveHandle.IsValid() && ActiveHandle->BindCompleteDelegate(FStreamableDelegate::CreateLambda([OnComplete]()
	{
		OnComplete.ExecuteIfBound();
	}));

	// Assets already resident (e.g. the hero BP from the previous level) give an already-completed
	// handle, and BindCompleteDelegate refuses to bind on those -- the callback would never fire and
	// WaitingPreload would sit until PreloadTimeoutSeconds.
	if (!bBound)
	{
		OnComplete.ExecuteIfBound();
	}
}
