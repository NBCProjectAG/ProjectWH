#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WHRunPhaseTypes.generated.h"

UENUM(BlueprintType)
enum class EWHRunPhaseType : uint8
{
	None = 0,
	Lobby,
	Exploration,
	BossFight,
	AugmentSelect,
	BossClearPortal,
	Cutscene,
	StageCombat,
	RunResult
};

USTRUCT(BlueprintType)
struct FWHRunReadyEntryStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<APlayerState> ReadyPlayer = nullptr;
};

USTRUCT(BlueprintType)
struct FWHRunPhasePayloadStruct
{
	GENERATED_BODY()

	// Absolute server world time seconds (GetWorld()->GetTimeSeconds()). Client calculates local remaining time.
	// Negative value indicates no active timer in this phase.
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	float PhaseEndTimeSeconds = -1.0f;

	// List of players who have confirmed readiness / selection in this phase (e.g. 2/3 ready).
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	TArray<FWHRunReadyEntryStruct> ReadyPlayers;
};

/**
 * FWHRunPhaseStateDataStruct
 * Atomic replication container combining phase enum and payload.
 * Prevents receipt order race conditions over the network.
 */
USTRUCT(BlueprintType)
struct FWHRunPhaseStateDataStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	EWHRunPhaseType PhaseType = EWHRunPhaseType::None;

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	FWHRunPhasePayloadStruct Payload;
};
