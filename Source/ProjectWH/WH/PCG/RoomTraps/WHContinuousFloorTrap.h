#pragma once

#include "CoreMinimal.h"
#include "WHRoomTrapBase.h"
#include "WHContinuousFloorTrap.generated.h"

/** Damages actors standing in its box at a fixed interval. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHContinuousFloorTrap : public AWHRoomTrapBase
{
	GENERATED_BODY()

public:
	AWHContinuousFloorTrap();

protected:
	virtual void BeginPlay() override;
	virtual void StartBehavior() override;
	virtual void StopBehavior() override;

	/** Time to show the warning phase before continuous damage starts. Zero starts damage immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.0"))
	float WarningDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.05"))
	float DamageInterval = 1.f;

	/** Apply once when a target enters, then respect Damage Interval. Also hits occupants when the trap starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing")
	bool bDamageOnEntry = false;

private:
	UFUNCTION()
	void HandleTargetEntered(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void EnterActive();
	void DamageOccupants();
	void TryDamageTarget(AActor* Target);

	FTimerHandle WarningTimerHandle;
	FTimerHandle DamageTimerHandle;
	TMap<TWeakObjectPtr<AActor>, double> LastDamageTimes;
};
