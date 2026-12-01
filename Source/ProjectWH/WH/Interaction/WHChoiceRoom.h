#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHInteractableComponent.h"
#include "WHChoiceRoom.generated.h"

class UWHChoiceRoomComponent;
class UBoxComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWHChoiceRoomType : uint8
{
	Clear,
	Treasure,
	Monster
};

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHChoiceRoomDoorInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()
public:
	UWHChoiceRoomDoorInteractableComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};

/** Use as a ChildActorComponent inside the single room Blueprint. */
UCLASS()
class PROJECTWH_API AWHChoiceRoomDoor : public AActor
{
	GENERATED_BODY()
public:
	AWHChoiceRoomDoor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool IsAvailable() const { return !bOpen && !bLockedOut; }
	void TryOpen(APawn* InteractingPawn);
	void BindRoom(UWHChoiceRoomComponent* InRoom, int32 InSlotIndex);
	void OpenDoor();
	void SetLockedOut(bool bInLockedOut);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UBoxComponent> InteractionBounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UStaticMeshComponent> DoorMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UBoxComponent> DoorBlocker;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UWHChoiceRoomDoorInteractableComponent> InteractableComponent;
	/** Distance the door mesh rises from its closed position. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Door", meta = (ClampMin = "0.0", Units = "cm"))
	float OpenHeight = 300.f;
	/** Time taken to raise the door. */
	UPROPERTY(EditAnywhere, Category = "WH|Choice Room|Door", meta = (ClampMin = "0.01", Units = "s"))
	float OpenDuration = 2.f;

private:
	void FitDoorBlocker();
	UFUNCTION()
	void OnRep_Open();
	UPROPERTY(ReplicatedUsing = OnRep_Open)
	bool bOpen = false;
	UPROPERTY(Replicated)
	bool bLockedOut = false;
	TWeakObjectPtr<UWHChoiceRoomComponent> Room;
	int32 SlotIndex = INDEX_NONE;
	FVector ClosedLocation = FVector::ZeroVector;
	float OpenElapsed = 0.f;
};

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHChoiceRoomButtonInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()
public:
	UWHChoiceRoomButtonInteractableComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};

/** Spawned only in the clear room. */
UCLASS()
class PROJECTWH_API AWHChoiceRoomButton : public AActor
{
	GENERATED_BODY()
public:
	AWHChoiceRoomButton();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void BindRoom(UWHChoiceRoomComponent* InRoom, int32 InSlotIndex);
	void TryUse(APawn* InteractingPawn);
	bool IsAvailable() const { return !bUsed && PullStartTime < 0.0; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UBoxComponent> InteractionBounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UStaticMeshComponent> HandleMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Choice Room")
	TObjectPtr<UWHChoiceRoomButtonInteractableComponent> InteractableComponent;
	UPROPERTY(EditDefaultsOnly, Category = "WH|Choice Room|Lever", meta = (ClampMin = "0.01", Units = "s"))
	float PullDuration = 0.35f;
	UPROPERTY(EditDefaultsOnly, Category = "WH|Choice Room|Lever")
	FRotator HandlePullRotation = FRotator(0.f, 0.f, 45.f);

private:
	UFUNCTION()
	void OnRep_PullStartTime();
	double GetSynchronizedTime() const;
	void FinishUse();
	UPROPERTY(ReplicatedUsing = OnRep_PullStartTime)
	double PullStartTime = -1.0;
	UPROPERTY(Replicated)
	bool bUsed = false;
	FQuat RestHandleRotation = FQuat::Identity;
	TWeakObjectPtr<UWHChoiceRoomComponent> Room;
	int32 SlotIndex = INDEX_NONE;
};
