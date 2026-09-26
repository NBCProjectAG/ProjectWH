#pragma once

#include "CoreMinimal.h"
#include "WHRunPhaseTypes.h"
#include "WHRunStateBase.generated.h"

class AWHGameState;
class UWHRunStateManagerComponent;
class APawn;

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
	virtual void OnBossDefeated(AActor* Boss) {}
	virtual void OnPortalEntered(APlayerState* Player) {}
	virtual void OnCutsceneFinished() {}
	virtual void OnStageCleared() {}

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	AWHGameState* GetGameState() const;

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetStateManager() const;

protected:
	UPROPERTY(Transient)
	TWeakObjectPtr<AWHGameState> GameState;
};
