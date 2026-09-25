#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHElementSelectionAltar.generated.h"

class USphereComponent;

/**
 * Placed in Stage1's empty first room (see PCG RoomSet). A player overlapping this altar gets
 * prompted (client-only UI, see UWHAugmentComponent::OnElementSelectionPrompted) to pick their
 * starting element; the pick is applied via UWHAugmentComponent::RequestSelectStartingElement.
 * Per-player, one-shot: each overlapping character is only prompted once.
 */
UCLASS()
class PROJECTWH_API AWHElementSelectionAltar : public AActor
{
	GENERATED_BODY()

public:
	AWHElementSelectionAltar();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "WH|Augment")
	TObjectPtr<USphereComponent> TriggerSphere;

	UFUNCTION()
	void OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:
	// Characters already prompted by this altar, so re-entering the trigger doesn't spam the UI.
	UPROPERTY()
	TArray<TObjectPtr<AActor>> AlreadyPromptedActors;
};
