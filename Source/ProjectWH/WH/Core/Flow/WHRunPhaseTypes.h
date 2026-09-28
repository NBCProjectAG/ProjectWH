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
	// 층 진행 중 (모드별 전투/탐색). 생존자가 화톳불 방에 들어가면 클리어 → Bonfire.
	Floor,
	// 화톳불 방: 부활, 휴식/증강, 포탈 투표, 제한 시간 (BONFIRE_FLOW.md)
	Bonfire,
	RunResult
};

// 층 모드. 각 장의 마지막 층은 Duel(보스전) 고정, 나머지는 일반 모드 중 무작위.
UENUM(BlueprintType)
enum class EWHFloorModeType : uint8
{
	None = 0,
	Annihilation,	// 섬멸: 모든 몬스터 처치 → 화톳불 방 열림
	Survival,		// 생존: 화톳불 방이 처음부터 열려 있음
	Duel			// 결투: 보스 처치 → 화톳불 방 열림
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

	// Floor: 층 클리어 조건 충족(보스 처치 / 섬멸 완료). "모든 몬스터를 처치했습니다!" 토스트용.
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	bool bFloorCleared = false;

	// Bonfire: 누군가 화톳불과 상호작용해서 포탈이 열렸는지
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	bool bPortalOpen = false;

	// Bonfire: 포탈 출발 투표 진행 중 (찬성자 = ReadyPlayers)
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	bool bVoteInProgress = false;

	// Bonfire: 반대로 끝난 투표의 재제안 가능 시각 (서버 시계). 음수면 쿨다운 없음.
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	float VoteCooldownEndTimeSeconds = -1.0f;

	// Bonfire: 제한 시간 종료 → 붕괴 연출 중 (PhaseEndTimeSeconds = 붕괴 끝나는 시각으로 바뀐다)
	UPROPERTY(BlueprintReadOnly, Category = "RunPhase")
	bool bCollapsing = false;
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
