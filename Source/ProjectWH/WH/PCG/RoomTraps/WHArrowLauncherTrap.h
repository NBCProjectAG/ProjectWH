#pragma once

#include "CoreMinimal.h"
#include "WHRoomTrapBase.h"
#include "WHArrowLauncherTrap.generated.h"

class AWHTrapArrowProjectile;
class UArrowComponent;

/** Warns, fires a forward arrow volley, then cools down. The arrow follows the room zone's yaw. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHArrowLauncherTrap : public AWHRoomTrapBase
{
	GENERATED_BODY()

public:
	AWHArrowLauncherTrap();
	bool HandleProjectileHit(AActor* Target);

protected:
	virtual void StartBehavior() override;
	virtual void StopBehavior() override;

	/** Place this component at the visible launch point in a Blueprint child. Local X is the firing direction. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow")
	TObjectPtr<UArrowComponent> Muzzle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow")
	TSubclassOf<AWHTrapArrowProjectile> ProjectileClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Timing", meta = (ClampMin = "0.0"))
	float InitialDelay = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Timing", meta = (ClampMin = "0.0"))
	float WarningDuration = 1.f;

	/** Minimum active time. Actual time also covers the final arrow's lifetime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Timing", meta = (ClampMin = "0.05"))
	float ActiveDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Timing", meta = (ClampMin = "0.0"))
	float CooldownDuration = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Timing")
	bool bLoop = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Volley", meta = (ClampMin = "1"))
	int32 ShotsPerVolley = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Volley", meta = (ClampMin = "0.05"))
	float TimeBetweenShots = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Volley", meta = (ClampMin = "1.0"))
	float ProjectileSpeed = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Arrow|Volley", meta = (ClampMin = "0.05"))
	float ProjectileLifetime = 1.5f;

private:
	void EnterWarning();
	void EnterActive();
	void FireNextArrow();
	void EnterCooldown();

	FTimerHandle PhaseTimerHandle;
	FTimerHandle ShotTimerHandle;
	TArray<TWeakObjectPtr<AWHTrapArrowProjectile>> SpawnedArrows;
	int32 FiredShots = 0;
};
