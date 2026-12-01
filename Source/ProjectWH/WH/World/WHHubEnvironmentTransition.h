#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WHHubEnvironmentTransition.generated.h"

class ACharacter;
class APlayerController;
class AWHPlayerController;
class UDataLayerAsset;
class USphereComponent;

/** Switches the two hub environments while the local player is behind a camera fade. */
UCLASS(Abstract, Blueprintable)
class PROJECTWH_API AWHHubEnvironmentTransition : public AActor
{
	GENERATED_BODY()

public:
	AWHHubEnvironmentTransition();
	virtual void Tick(float DeltaSeconds) override;

	void BeginRemotePlayerFade(AWHPlayerController& PlayerController, uint32 Sequence, bool bRuined);
	void ConfirmRemotePlayerFade(AWHPlayerController& PlayerController, uint32 Sequence);
	void WaitForRemotePlayerReveal(AWHPlayerController& PlayerController, uint32 Sequence, bool bRuined);
	void ConfirmRemotePlayerReady(AWHPlayerController& PlayerController, uint32 Sequence);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category = "Hub Transition")
	TObjectPtr<UDataLayerAsset> NormalLayer;

	UPROPERTY(EditDefaultsOnly, Category = "Hub Transition")
	TObjectPtr<UDataLayerAsset> RuinedLayer;

private:
	enum class EPhase : uint8
	{
		Idle,
		FadingOut,
		ShowingDestination,
		HidingSource,
		WaitingForClient
	};

	struct FPlayerHold
	{
		void FreezeMovement();
		void Release(APlayerController* PlayerController);

		TWeakObjectPtr<ACharacter> Pawn;
		EMovementMode SavedMode = MOVE_None;
		uint8 SavedCustomMode = 0;
		bool bFrozen = false;
		bool bHadPawnView = false;
	};

	UFUNCTION()
	void OnTriggerEntered(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 BodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnTriggerExited(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 BodyIndex);

	void RequestTransition(AActor* OtherActor, UPrimitiveComponent* OtherComponent);
	void BeginLayerSwitch();
	void RollBack();
	void FinishTransition(bool bFadeIn);
	void TickRemotePlayerFade(float Now);
	void FinishRemotePlayerFade(bool bFadeIn);
	bool IsStreamingComplete(uint64 ChangeFrame) const;
	bool HasWalkableFloor(ACharacter* Player) const;
	bool CanFreeze(ACharacter* Player) const;
	bool AreDestinationLayersActive(bool bRuined) const;
	bool SetLayerState(bool bRuined, bool bVisible) const;

	TWeakObjectPtr<USphereComponent> Trigger;
	FPlayerHold AuthorityHold;
	TWeakObjectPtr<APlayerController> Controller;
	EPhase Phase = EPhase::Idle;
	bool bShowingRuined = false;
	bool bDestinationRuined = false;
	bool bFadeToRuined = false;
	bool bRollingBack = false;
	bool bCameraCovered = false;
	float PhaseStartTime = 0.f;
	float LayerSwitchTime = 0.f;
	float Deadline = 0.f;
	uint64 LayerChangeFrame = 0;
	uint32 TransitionSequence = 0;

	TWeakObjectPtr<AWHPlayerController> RemoteLocalController;
	FPlayerHold ClientHold;
	uint32 RemoteSequence = 0;
	float RemoteFadeOutEnd = 0.f;
	float RemoteDeadline = 0.f;
	uint64 RemoteLayerChangeFrame = 0;
	bool bRemoteFadeAcknowledged = false;
	bool bRemoteRevealRequested = false;
	bool bRemoteDestinationRuined = false;
	bool bRemoteFadeToRuined = false;
};
