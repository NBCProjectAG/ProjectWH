#pragma once

#include "CoreMinimal.h"
#include "WHRunPhaseTypes.h"
#include "WHRunStateBase.generated.h"

class AWHGameState;
class UWHRunStateManagerComponent;
class APawn;
class AWHBonfire;

/**
 * UWHRunStateBase
 * Abstract base class for server-authoritative run phase states.
 * Server instantiates and executes this state object.
 * Clients do NOT instantiate this object; clients receive replicated FWHRunPhaseStateDataStruct.
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class PROJECTWH_API UWHRunStateBase : public UObject
{
	GENERATED_BODY()

public:
	UWHRunStateBase();

	// Called once on the server when entering this state.
	virtual void OnEnterState(AWHGameState* InGameState);

	// Called every frame on the server while this state is active.
	virtual void OnUpdateState(float DeltaTime);

	// Called once on the server when exiting this state.
	virtual void OnExitState();

	// Returns the mapped enum phase type.
	virtual EWHRunPhaseType GetPhaseType() const PURE_VIRTUAL(UWHRunStateBase::GetPhaseType, return EWHRunPhaseType::None;);

	// Populates minimal data that needs to be replicated to clients (e.g. countdown timer, ready players).
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const {}

	// 외부 시스템 -> FSM 입력 이벤트 (서버 전용). AWHGameMode::Notify*()가 현재 상태로 그대로 전달한다.
	// 기본은 무시 — 해당 이벤트에 반응해야 하는 상태만 오버라이드해서 전이 여부를 판단한다.
	virtual void OnAllPlayersLoaded() {}
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) {}
	/** 누가 나갔음. 나간 사람의 컨트롤러·캐릭터는 이미 정리돼 PlayerArray/컨트롤러 목록에 없다 */
	virtual void OnPlayerLeft() {}
	virtual void OnBossDefeated(AActor* Boss) {}
	virtual void OnStageCleared() {}
	virtual void OnBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire) {}
	virtual void OnFloorReady(APlayerController* Player, AActor* StartRoom) {}
	virtual void OnBonfireInteracted(APlayerState* Player) {}
	virtual void OnPortalVoteRequested(APlayerState* Player) {}
	virtual void OnPortalVote(APlayerState* Player, bool bAgree) {}

	/** 맵 로드 직후 화면을 덮어야 하는 작업(층 생성 등)을 하는 중이면 true — 그동안 레벨 로딩화면을 걷지 않는다 */
	virtual bool HoldsLoadingScreen() const { return false; }

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	AWHGameState* GetGameState() const;

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetStateManager() const;

protected:
	/** 다음 상태로 전이. 호출 후 이 객체는 종료된 상태이므로 멤버를 더 건드리지 말 것. */
	void TransitionTo(TSubclassOf<UWHRunStateBase> NextStateClass);

	/** 클라와 공유되는 서버 시계 (payload의 PhaseEndTimeSeconds 기준) */
	float GetServerTimeSeconds() const;

	/** 살아있는 캐릭터를 조종 중인 플레이어 (사망/관전/폰 없음 제외) */
	TArray<APlayerState*> GetAlivePlayers() const;

	/** 생존자가 0명이면 RunResult로 전이하고 true. 전투 상태들의 OnPlayerDied에서 호출. */
	bool TryEndRunOnWipe();

	/** 증강 선택 / 포탈 진입 등 "누가 끝냈는지" 목록을 payload 형식으로 변환 */
	static void FillReadyPlayers(const TSet<TWeakObjectPtr<APlayerState>>& Players, FWHRunPhasePayloadStruct& OutPayload);

	UPROPERTY(Transient)
	TWeakObjectPtr<AWHGameState> GameState;
};
