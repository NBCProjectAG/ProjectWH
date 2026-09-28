#include "DefaultAssetPreloader.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

void FDefaultAssetPreloader::PreloadAssets(const TArray<FPrimaryAssetType>& AssetTypes, FSimpleDelegate OnComplete)
{
	if (AssetTypes.Num() == 0)
	{
		OnComplete.ExecuteIfBound();
		return;
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	TArray<TSharedPtr<FStreamableHandle>> Handles;
	Handles.Reserve(AssetTypes.Num());

	for (const FPrimaryAssetType& AssetType : AssetTypes)
	{
		if (TSharedPtr<FStreamableHandle> Handle = AssetManager.LoadPrimaryAssetsWithType(AssetType))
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
