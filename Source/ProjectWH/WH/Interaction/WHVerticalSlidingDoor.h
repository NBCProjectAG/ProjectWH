#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "WHVerticalSlidingDoor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWHVerticalDoorDirection : uint8
{
	Up,
	Down
};

USTRUCT()
struct FWHVerticalDoorMotion
{
	GENERATED_BODY()

	UPROPERTY()
	bool bOpen = false;

	UPROPERTY()
	float StartTime = -1.f;

	UPROPERTY()
	float StartFraction = 0.f;
};

/** A reusable door that changes state each time a player enters its trigger. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHVerticalSlidingDoor : public AActor
{
	GENERATED_BODY()

public:
	AWHVerticalSlidingDoor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "WH|Door")
	void OpenDoor();

	UFUNCTION(BlueprintCallable, Category = "WH|Door")
	void CloseDoor();

	UFUNCTION(BlueprintCallable, Category = "WH|Door")
	void ToggleDoor();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Door")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Door")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Door")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Door|Movement", meta = (ClampMin = "0.0", Units = "cm"))
	float MoveDistance = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Door|Movement", meta = (ClampMin = "0.01", Units = "s"))
	float MoveDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Door|Movement")
	EWHVerticalDoorDirection OpenDirection = EWHVerticalDoorDirection::Up;

	/** An initially open door closes on its first trigger entry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Door|Trigger")
	bool bInitiallyOpen = false;

	/** Disable to keep the door in its new state after the first entry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Door|Trigger")
	bool bToggleOnReentry = true;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Motion)
	FWHVerticalDoorMotion Motion;

	FVector ClosedLocation = FVector::ZeroVector;
	bool bHasTriggered = false;
	FTimerHandle InitialOverlapCheckTimer;

	UFUNCTION()
	void OnRep_Motion();

	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
		const FHitResult& SweepResult);

	void SetDoorOpen(bool bNewOpen);
	void CheckCurrentOverlaps();
	void UpdateDoorPosition();
	float GetOpenFraction() const;
	float GetSynchronizedTime() const;
};
