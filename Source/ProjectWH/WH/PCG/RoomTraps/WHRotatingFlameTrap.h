#pragma once

#include "CoreMinimal.h"
#include "WHRoomTrapBase.h"
#include "WHRotatingFlameTrap.generated.h"

class UArrowComponent;
class USceneComponent;

/** Two opposite flame lanes rotate around the actor. Only their current positions deal damage. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRotatingFlameTrap : public AWHRoomTrapBase
{
	GENERATED_BODY()

public:
	AWHRotatingFlameTrap();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void StartBehavior() override;
	virtual void StopBehavior() override;

	/** Attach both flame visuals under this pivot so they rotate with the damage lanes. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame")
	TObjectPtr<USceneComponent> RotationPivot;

	/** Local +X flame origin. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame")
	TObjectPtr<UArrowComponent> ForwardMuzzle;

	/** Local -X flame origin. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame")
	TObjectPtr<UArrowComponent> BackwardMuzzle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area")
	TObjectPtr<UBoxComponent> ForwardFlameBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area")
	TObjectPtr<UBoxComponent> BackwardFlameBounds;

	/** Reach of each flame, measured from the centre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area", meta = (ClampMin = "1.0"))
	float FlameLength = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area", meta = (ClampMin = "1.0"))
	float FlameHalfWidth = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area", meta = (ClampMin = "1.0"))
	float FlameHalfHeight = 100.f;

	/** Height of the rotating flame origins above a floor-spawned actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Area", meta = (ClampMin = "0.0"))
	float FlameCenterHeight = 100.f;

	/** Negative values rotate clockwise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Timing")
	float RotationSpeedDegreesPerSecond = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Timing", meta = (ClampMin = "0.0"))
	float WarningDuration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Timing", meta = (ClampMin = "0.02"))
	float DamageCheckInterval = 0.05f;

	/** A target that stays in the flame can take another hit after this interval. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame|Timing", meta = (ClampMin = "0.02"))
	float HitCooldown = 0.5f;

	/** Replicated start time keeps the visual pivot aligned with the server's damage lanes. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "WH|Trap|Rotating Flame")
	float RotationStartServerTime = -1.f;

private:
	void EnterActive();
	void UpdateRotation();
	void CheckFlameContacts();
	float GetSynchronizedTime() const;

	FTimerHandle WarningTimerHandle;
	FTimerHandle DamageTimerHandle;
	TMap<TWeakObjectPtr<AActor>, float> LastHitTimes;
};
