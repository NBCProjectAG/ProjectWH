#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRunPhaseTypes.h"
#include "WHRunStateManagerComponent.generated.h"

class UWHRunStateBase;
class AWHGameState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHOnPhaseChangedDelegate, EWHRunPhaseType, NewPhase, EWHRunPhaseType, PreviousPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnPhasePayloadUpdatedDelegate, const FWHRunPhasePayloadStruct&, NewPayload);

/**
 * UWHRunStateManagerComponent
 * Attached to AWHGameState.
 * Server executes state transitions and updates.
 * Atomically replicates FWHRunPhaseStateDataStruct to all clients.
 * Integrates with GameplayMessageRouter (GMR) for event broadcasting.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRunStateManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRunStateManagerComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Server-only: Transition to a new phase state.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase")
	void ChangeState(TSubclassOf<UWHRunStateBase> NewStateClass);

	// Server-only: Re-read payload from the current active state and replicate if changed.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase")
	void RefreshCurrentPhasePayload();

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	EWHRunPhaseType GetCurrentPhaseType() const { return CurrentPhaseStateData.PhaseType; }

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	const FWHRunPhaseStateDataStruct& GetCurrentPhaseStateData() const { return CurrentPhaseStateData; }

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateBase* GetCurrentStateInstance() const { return CurrentStateInstance; }

	UPROPERTY(BlueprintAssignable, Category = "RunPhase")
	FWHOnPhaseChangedDelegate OnPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "RunPhase")
	FWHOnPhasePayloadUpdatedDelegate OnPhasePayloadUpdated;

protected:
	UFUNCTION()
	void OnRep_PhaseStateData(const FWHRunPhaseStateDataStruct& PreviousStateData);

	// Server-only active state object instance
	UPROPERTY(Transient)
	TObjectPtr<UWHRunStateBase> CurrentStateInstance = nullptr;

	// Atomically replicated phase state data (Enum + Payload)
	UPROPERTY(ReplicatedUsing = OnRep_PhaseStateData)
	FWHRunPhaseStateDataStruct CurrentPhaseStateData;

private:
	AWHGameState* GetOwningGameState() const;
	void BroadcastStateChangeEvents(EWHRunPhaseType PreviousPhase, bool bPhaseChanged, bool bPayloadChanged);
};
