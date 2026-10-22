#include "WHLocalPlayer.h"
#include "Engine/GameInstance.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"

FString UWHLocalPlayer::GetGameLoginOptions() const
{
	const UWHFrontendFlowSubsystem* FrontendFlow = GetGameInstance() ? GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>() : nullptr;
	const FPrimaryAssetId HeroId = FrontendFlow ? FrontendFlow->GetSelectedHeroId() : FPrimaryAssetId();
	if (!HeroId.IsValid())
	{
		return FString();
	}
	return FString::Printf(TEXT("Hero=%s"), *HeroId.PrimaryAssetName.ToString());
}
