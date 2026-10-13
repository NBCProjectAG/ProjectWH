#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHRoomTimedCombatStarter.generated.h"

class APawn;
class UBoxComponent;
class UStaticMeshComponent;
class UWHRoomComponent;
class UWHRoomTimedCombatStarterInteractableComponent;

/** Interactable object that starts a room's Timed Combat rule once. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRoomTimedCombatStarter : public AActor
{
	GENERATED_BODY()

public:
	AWHRoomTimedCombatStarter();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsAvailable() const { return bAvailable; }
	void TryUse(APawn* InteractingPawn);

	/** Server: enable or disable this start object while the room is active. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room|Timed Combat")
	void SetStarterEnabled(bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Set only when this actor is not a Child Actor of the room. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Room|Timed Combat")
	TObjectPtr<AActor> RoomActorOverride;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Timed Combat")
	bool bEnableWhenRoomStarts = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Timed Combat")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Timed Combat")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Timed Combat")
	TObjectPtr<UWHRoomTimedCombatStarterInteractableComponent> InteractableComponent;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleStartRequested(UWHRoomComponent* Room);
	void SetAvailable(bool bInAvailable);

	UPROPERTY(Replicated)
	bool bAvailable = false;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
};
