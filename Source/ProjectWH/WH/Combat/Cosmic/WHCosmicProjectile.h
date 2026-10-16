#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHProjectile.h"
#include "WHCosmicProjectile.generated.h"

class AWHCosmicCollapse;
class AWHCosmicSatellite;

/**
 * AWHCosmicProjectile
 * Cosmic Skill1 "Star Bolt". Every tier is a BP of this class with different options:
 * - T1: MassPerHit only
 * - T2: + SatelliteClass (each cast leaves an orbiting satellite, up to MaxSatellites)
 * - T3 Supernova: + ImpactRadius (hit splashes damage + mass around the target)
 * - T3 BlackHole: + bDragEnemies (slow, flies through enemies dragging them along, collapses where it ends)
 * (T3 Pulsar is AWHCosmicPulsarBolt.)
 * The Cosmic basic attack bolt is also this class, with bCanTriggerCollapse off.
 */
UCLASS()
class PROJECTWH_API AWHCosmicProjectile : public AWHProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicProjectile();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnServerHitTarget(AActor* Target, const FHitResult& Hit) override;
	virtual void OnServerImpact(const FHitResult& Hit, AActor* DirectTarget) override;

	void SpawnSatellite();

	UFUNCTION()
	void OnDragOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void TickDrag();

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 MassPerHit = 1;

	/** false: hits only stack mass, never set off a collapse (basic attack). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bCanTriggerCollapse = true;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** > 0: other enemies within this radius of the hit get SplashMass (mass only, no damage). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0"))
	float SplashMassRadius = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "SplashMassRadius > 0"))
	int32 SplashMass = 1;

	/** > 0: the bolt bursts here — damage + mass on every enemy within this radius, also when it hits the floor or a wall. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float ImpactRadius = 0.0f;

	/** Spawned around the caster on each cast (T2+). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicSatellite> SatelliteClass;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 MaxSatellites = 3;

	/** BlackHole: passes through enemies, drags each one it touches, collapses where it stops. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bDragEnemies = false;

	/** BlackHole: cm/s the dragged enemies are pulled toward the bolt. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bDragEnemies"))
	float DragSpeed = 3000.0f;

	TArray<TWeakObjectPtr<AActor>> DraggedActors;
	FTimerHandle DragTimerHandle;
};
