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
	ActiveHandle->BindCompleteDelegate(FStreamableDelegate::CreateLambda([OnComplete]()
	{
		OnComplete.ExecuteIfBound();
	}));
}
