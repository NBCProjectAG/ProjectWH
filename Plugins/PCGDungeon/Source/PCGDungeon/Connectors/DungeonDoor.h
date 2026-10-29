#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonDoor.generated.h"

class UBoxComponent;
class USoundBase;

/**
 * Sliding door between two rooms. The game decides when it opens (server SetOpen, replicated) — the door
 * itself never reacts to who walks up to it. TriggerVolume is the area in front of/behind the door that
 * the game can watch (e.g. "players gathered at this door").
 */
UCLASS()
class PCGDUNGEON_API ADungeonDoor : public AActor
{
	GENERATED_BODY()

public:
	ADungeonDoor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Asset socket for the door mesh — assign the purchased door mesh here (in a Blueprint subclass
	// or per-instance) rather than hardcoding it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	// Overlaps pawns only; spans both sides of the doorway by default (door local Y = across the passage).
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

	// Server: open or close. Clients follow through replication.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dungeon")
	void SetOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "Dungeon")
	bool IsOpen() const { return bIsOpen; }

	// Server: show child actor lights and effects once an adjacent room is cleared.
	void SetChildActorEffectsEnabled(bool bEnabled);

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;

	// Every machine, whenever the door starts opening/closing — hook extra effects here.
	UFUNCTION(BlueprintImplementableEvent, Category = "Dungeon")
	void OnOpenChanged(bool bOpen);

private:
	UFUNCTION()
	void OnRep_IsOpen();
	UFUNCTION()
	void OnRep_ChildActorEffectsEnabled();

	void StartMove();
	void TickMove();
	void ApplyChildActorEffects();

	UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
	bool bIsOpen = false;

	UPROPERTY(ReplicatedUsing = OnRep_ChildActorEffectsEnabled)
	bool bChildActorEffectsEnabled = false;

	FVector ClosedLocation = FVector::ZeroVector;
	FVector MoveStartLocation = FVector::ZeroVector;
	FVector MoveTargetLocation = FVector::ZeroVector;
	float MoveElapsed = 0.f;
	FTimerHandle MoveTimerHandle;
};
