#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonDoor.generated.h"

class UBoxComponent;
class USoundBase;

/** Sliding door that opens when a "Player"-tagged actor enters its trigger box and closes when it leaves. */
UCLASS()
class PCGDUNGEON_API ADungeonDoor : public AActor
{
	GENERATED_BODY()

public:
	ADungeonDoor();

	// Asset socket for the door mesh — assign the purchased door mesh here (in a Blueprint subclass
	// or per-instance) rather than hardcoding it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<UBoxComponent> TriggerVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Audio")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Audio")
	TObjectPtr<USoundBase> CloseSound;

	// How far (local space) the door slides when opening.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Motion")
	FVector OpenOffset = FVector(0.f, 0.f, 200.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon|Motion", meta = (ClampMin = "0.01"))
	float MoveDuration = 1.0f;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnTriggerEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

private:
	void OpenDoor();
	void CloseDoor();
	void TickMove();

	FVector ClosedLocation = FVector::ZeroVector;
	FVector MoveStartLocation = FVector::ZeroVector;
	FVector MoveTargetLocation = FVector::ZeroVector;
	float MoveElapsed = 0.f;
	bool bIsOpen = false;
	FTimerHandle MoveTimerHandle;
};
