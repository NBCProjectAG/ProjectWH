#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHJumpPlatformSwitch.generated.h"

class APawn;
class UBoxComponent;
class UStaticMeshComponent;
class UWHJumpPlatformSwitchInteractableComponent;
class UWHRoomComponent;

/** Reveals every jump platform in the same room with a matching group number. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHJumpPlatformSwitch : public AActor
{
	GENERATED_BODY()

public:
	AWHJumpPlatformSwitch();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsAvailable() const { return bAvailable; }
	void TryUse(APawn* InteractingPawn);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Jump Platform|Switch")
	void SetSwitchEnabled(bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Set only when the switch is not a Child Actor of the room. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Jump Platform|Switch")
	TObjectPtr<AActor> RoomActorOverride;

	/** All platforms with this positive group number are revealed together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch", meta = (ClampMin = "1"))
	int32 TargetPlatformGroup = 1;

	/** Seconds before the activated platforms disappear again. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch", meta = (ClampMin = "0.1", UIMin = "0.1"))
	float ActivationDuration = 5.f;

	/** Allow the switch to be used again after the platforms disappear. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch")
	bool bReusableAfterTimeout = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch")
	bool bEnableWhenRoomStarts = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Switch")
	TObjectPtr<UWHJumpPlatformSwitchInteractableComponent> InteractableComponent;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void SetAvailable(bool bInAvailable);
	void FinishActivation();
	void DeactivatePlatforms();

	UPROPERTY(Replicated)
	bool bAvailable = false;

	bool bUsed = false;
	bool bEnabledByLogic = true;
	FTimerHandle ActivationTimerHandle;
	TArray<TWeakObjectPtr<class AWHJumpPlatformBase>> ActivatedPlatforms;
	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
};
