#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHRoomSpawnerChoice.generated.h"

class APawn;
class UBoxComponent;
class UStaticMeshComponent;
class UWHRoomComponent;
class UWHRoomSpawnerChoiceInteractableComponent;

/** Reusable room choice object. Every spawner with the same positive number on its room starts together. */
UCLASS()
class PROJECTWH_API AWHRoomSpawnerChoice : public AActor
{
	GENERATED_BODY()

public:
	AWHRoomSpawnerChoice();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsAvailable() const { return bAvailable; }
	void TryUse(APawn* InteractingPawn);

	/** Server: enable after another gimmick condition, or disable temporarily. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room|Choice")
	void SetChoiceEnabled(bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual float GetSpawnerStartDelay() const { return 0.f; }
	virtual void OnChoiceUsed() {}

	/** For a separately placed actor. Child Actors find their parent room automatically. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Room|Choice")
	TObjectPtr<AActor> RoomActorOverride;

	/** All spawners on this room with this number start when this object is used. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "WH|Room|Choice", meta = (ClampMin = "1"))
	int32 SpawnerNumber = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Choice")
	bool bEnableWhenRoomStarts = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Choice")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Choice")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Room|Choice")
	TObjectPtr<UWHRoomSpawnerChoiceInteractableComponent> InteractableComponent;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber);
	void SetAvailable(bool bInAvailable);

	UPROPERTY(Replicated)
	bool bAvailable = false;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
};
