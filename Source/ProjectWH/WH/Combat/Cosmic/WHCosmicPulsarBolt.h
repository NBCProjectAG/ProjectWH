#pragma once

#include "CoreMinimal.h"
#include "WHCosmicProjectile.h"
#include "WHCosmicPulsarBolt.generated.h"

class UNiagaraSystem;

/**
 * AWHCosmicPulsarBolt
 * Cosmic Skill1 T3 Pulsar: doesn't fly. Fires NumShots short laser beams from where it spawned,
 * along its spawn direction. Each beam hits every enemy on the line (damage + MassPerHit) and
 * stops at walls. Keeps T2's satellite (SatelliteClass) like the other T3 bolts.
 */
UCLASS()
class PROJECTWH_API AWHCosmicPulsarBolt : public AWHCosmicProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicPulsarBolt();

protected:
	virtual void BeginPlay() override;

	void FireShot();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_ShowBeam(FVector Start, FRotator Direction, float Length);

	/** NS_Laser_Astral: beam along local +X, length from the "Beam End" user float. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraSystem> BeamVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	FName BeamLengthParameter = TEXT("Beam End");

	/** Beam VFX thickness (local Y/Z scale; length stays BeamRange). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.01"))
	float BeamVFXWidthScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 NumShots = 3;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float ShotInterval = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float BeamRange = 2500.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float BeamRadius = 40.0f;

	/** Delay before the first shot (lets the spawning ability finish setting damage GE/tags). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float FirstShotDelay = 0.05f;

	/** Kept alive this long after the last shot so the beam VFX can finish. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float VFXLingerSeconds = 1.0f;

private:
	int32 ShotsFired = 0;
	FTimerHandle ShotTimerHandle;
};
