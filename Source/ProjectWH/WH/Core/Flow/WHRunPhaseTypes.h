#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WHRunPhaseTypes.generated.h"

class APawn;

UENUM(BlueprintType)
enum class EWHRunPhaseType : uint8
{
	None = 0,
	// 고정 데디서버로 ClientTravel한 직후, AWHGameState가 막 생성되어 파티원 전원의 맵 로딩
	// 완료를 기다리는 초단기 대기 상태. 프론트엔드의 매칭(Hub 안 세션 레이어)과 헷갈리지 않도록
	// "Matching"이 아니라 Staging으로 명명 — 매칭은 이 시점 이전에 이미 끝나있음.
	Staging,
	Exploration,
	BossFight,
	AugmentSelect,
	BossClearPortal,
	Cutscene,
	StageCombat,
	RunResult
};

// RunResult 페이즈에서만 의미 있음. 나머지 페이즈는 None.
UENUM(BlueprintType)
enum class EWHRunOutcomeType : uint8
{
	None = 0,
	Cleared,
	Wiped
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

	// RunResult 페이즈에서 클리어/전멸 구분용. 그 외 페이즈는 None.
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	EWHRunOutcomeType Outcome = EWHRunOutcomeType::None;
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

/** GMR payload: Message.Run.PhaseChanged.<Phase> */
USTRUCT(BlueprintType)
struct FWHRunPhaseChangedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	EWHRunPhaseType NewPhase = EWHRunPhaseType::None;

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	EWHRunPhaseType PreviousPhase = EWHRunPhaseType::None;

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	FWHRunPhasePayloadStruct Payload;
};

/** GMR payload: Message.Run.PlayerDied / Message.Run.PlayerRejoined */
USTRUCT(BlueprintType)
struct FWHRunPlayerMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<APlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<APawn> Pawn = nullptr;
};
