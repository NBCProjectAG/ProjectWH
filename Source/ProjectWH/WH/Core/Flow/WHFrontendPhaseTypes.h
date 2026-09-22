#pragma once

#include "CoreMinimal.h"
#include "WHFrontendPhaseTypes.generated.h"

/**
 * EWHFrontendPhaseType
 * Client-local only. Covers the journey before the player ever connects to a
 * dedicated server: MainMenu -> TutorialVideo -> CharacterSelect ->
 * TutorialPractice -> Hub. No replication, no server authority.
 * Contrast with EWHRunPhaseType (WHRunPhaseTypes.h), which is the
 * server-authoritative, replicated FSM for Stage1 onward.
 */
UENUM(BlueprintType)
enum class EWHFrontendPhaseType : uint8
{
	None = 0,
	MainMenu,
	TutorialVideo,
	CharacterSelect,
	TutorialPractice,
	Hub
};

// GMR BroadcastMessage는 USTRUCT 페이로드가 필요해서 enum을 그냥 못 넘긴다 — 이 구조체로 감싼다.
USTRUCT(BlueprintType)
struct FWHFrontendPhaseChangedStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Frontend")
	EWHFrontendPhaseType NewPhase = EWHFrontendPhaseType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Frontend")
	EWHFrontendPhaseType PreviousPhase = EWHFrontendPhaseType::None;
};
