#pragma once

#include "CoreMinimal.h"
#include "WHRunPhaseTypes.h"
#include "WHRunStateBase.generated.h"

class AWHGameState;
class UWHRunStateManagerComponent;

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

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	AWHGameState* GetGameState() const;

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetStateManager() const;

protected:
	UPROPERTY(Transient)
	TWeakObjectPtr<AWHGameState> GameState;
};
