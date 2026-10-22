#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManagerTypes.h"
#include "TransitionScreenTypes.generated.h"

class UWorld;

USTRUCT(BlueprintType)
struct TRANSITIONSCREENCORE_API FTransitionRequest
{
	GENERATED_BODY()

	// Level to travel to. Used for the WaitingPreload level-ready check either way; see
	// bPerformLocalOpenLevel for whether the subsystem also actually calls OpenLevel with it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	TSoftObjectPtr<UWorld> TargetLevel;

	// Optional fallback or short level name (e.g. "L_WH_MainMenu"). Used if TargetLevel is not set,
	// allowing the engine to resolve the map regardless of its content folder location.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	FName TargetLevelName = NAME_None;

	// Primary asset types to preload before hiding the screen. Empty = skip the preload wait.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	TArray<FPrimaryAssetType> AssetTypesToPreload;

	// Individual primary assets to preload, for when only some assets of a type are needed
	// (e.g. the characters actually picked). Loaded together with AssetTypesToPreload.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	TArray<FPrimaryAssetId> AssetIdsToPreload;

	// Asset bundles to load along with every preloaded primary asset (both lists above).
	// Empty = load only the primary assets themselves and their hard references.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	TArray<FName> PreloadBundles;

	// If true (the default), the subsystem calls UGameplayStatics::OpenLevel(TargetLevel) itself --
	// the right choice for single-player/local travel. Set this false for a networked transition
	// where the level change is actually driven by the server (GameMode::ServerTravel) and the
	// client must not independently call OpenLevel; the subsystem still shows the widget, preloads
	// assets, and detects the level finishing loading (via PostLoadMapWithWorld) exactly as before,
	// it just doesn't initiate the load itself.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	bool bPerformLocalOpenLevel = true;

	// Lets a multiplayer extension (or project code) know this transition should wait on
	// an extra peer-sync gate before hiding. Ignored by Core if nothing is bound.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TransitionScreen")
	bool bRequiresPeerSync = false;
};
