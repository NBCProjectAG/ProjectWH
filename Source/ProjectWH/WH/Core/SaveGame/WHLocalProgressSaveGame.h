#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "WHLocalProgressSaveGame.generated.h"

/**
 * UWHLocalProgressSaveGame
 * Purely local, per-machine "have I seen this before" flags for the
 * frontend flow (intro video, tutorial practice level). These must survive
 * closing and relaunching the game, so they live here rather than in
 * UGameInstanceSubsystem (which resets every launch).
 */
UCLASS()
class PROJECTWH_API UWHLocalProgressSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static const FString SaveSlotName;
	static const int32 UserIndex;

	UPROPERTY(BlueprintReadWrite, Category = "Progress")
	bool bHasWatchedIntro = false;

	UPROPERTY(BlueprintReadWrite, Category = "Progress")
	bool bHasCompletedTutorialPractice = false;

	// Loads the save slot, creating a fresh default instance if it doesn't exist yet.
	static UWHLocalProgressSaveGame* LoadOrCreate();

	// Saves this instance back to the fixed slot.
	void SaveProgress();
};
