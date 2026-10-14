#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHPersistentField.h"
#include "WHCosmicField.generated.h"

class AWHCosmicCollapse;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * AWHCosmicField
 * Cosmic Skill2 "Nebula". Every tier is a BP of this class with different options:
 * - T1: MassPerTick only (stacks; collapses are Skill1's job unless bCanTriggerCollapse)
 * - T2: + bBurstOnEnd (a star grows in the middle and bursts when the field ends; with bCanTriggerCollapse,
 *       enemies with at least BurstCollapseMinMass collapse)
 * - T3 Supernova: bigger burst, BurstCollapseMinMass 1
 * - T3 BlackHole: + PullSpeed (drags everyone inside toward the center), more mass per tick
 * - T3 Pulsar: shorter TickInterval (pulses twice a second)
 */
UCLASS()
class PROJECTWH_API AWHCosmicField : public AWHPersistentField
{
	GENERATED_BODY()

public:
	AWHCosmicField();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnServerTickTarget(AActor* Target) override;
	virtual void OnFieldEnded() override;

	void TickPull();

	// --- Falling stars: cosmetic, every machine except a dedicated server. Moved and traced here (not in
	// Niagara) so each one reliably stops on the ground or an enemy and plays StarHitVFX there.

	/** Magic circle the stars pour out of: StarSpawnHeight above the field, shown from spawn until the field ends. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraComponent> StarCircleVFXComponent;

	/** Falling star, moved by code — use a moving-projectile system (e.g. Projectile_Small). Empty = no stars. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraSystem> StarVFX;

	/** Played where a star hits the ground or an enemy. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraSystem> StarHitVFX;

	/** StarHitVFX is switched off after this many seconds and fades out (the pack asset loops forever). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarHitVFXDuration = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarsPerSecond = 1.5f;

	/** Stars start this high above the field, anywhere within StarSpawnRadius of its center. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	float StarSpawnHeight = 1000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarSpawnRadius = 200.0f;

	/** Fall acceleration and top speed (cm/s², cm/s). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarGravity = 980.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarMaxSpeed = 1000.0f;

	/** Optional extra visual for the growing star (T2+). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraComponent> CoreVFXComponent;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 MassPerTick = 1;

	/** false: the field only stacks mass and never sets off a collapse (collapses belong to Skill1). Also gates the burst's collapse. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bCanTriggerCollapse = false;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** > 0: cm/s pull toward the center while the field is live (BlackHole). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float PullSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bBurstOnEnd = false;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	float BurstRadius = 300.0f;

	/** Enemies inside the burst holding at least this much mass collapse on the spot. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	int32 BurstCollapseMinMass = 3;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	TObjectPtr<UNiagaraSystem> BurstVFX;

private:
	struct FFallingStar
	{
		TWeakObjectPtr<UNiagaraComponent> VFX;
		FVector Location;
		float Speed = 0.0f;
	};

	void SpawnStar();

	/** Moves Star by DeltaSeconds; returns false once it hit something (or was lost) and is done. */
	bool MoveStar(FFallingStar& Star, float DeltaSeconds);

	TArray<FFallingStar> FallingStars;
	FTimerHandle PullTimerHandle;
	FTimerHandle StarSpawnTimerHandle;
};
