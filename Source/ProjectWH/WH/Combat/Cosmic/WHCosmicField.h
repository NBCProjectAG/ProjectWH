#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHPersistentField.h"
#include "WHCosmicField.generated.h"

class AWHCosmicCollapse;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicField
 * Cosmic Skill2 "Nebula". Damage comes only from the falling stars: each one that lands hurts the enemies
 * within StarHitRadius of where it hit. Every tier is a BP of this class with different options:
 * - T1: MassPerStarHit only (stacks; collapses are Skill1's job unless bCanTriggerCollapse)
 * - T2: + bBurstOnEnd (a star grows in the middle and bursts when the field ends; with bCanTriggerCollapse,
 *       enemies with at least BurstCollapseMinMass collapse)
 * - T3 (one BP, BP_WHField_Nebula_Supernova): bigger burst, BurstCollapseMinMass 1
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnFieldEnded() override;

	void TickPull();

	// --- Falling stars: simulated on every machine from the same StarSeed (same times and spots). The server's
	// stars deal the damage; the others only show (a dedicated server spawns no VFX). Moved and traced here
	// (not in Niagara) so each one reliably stops on the ground or an enemy and plays StarHitVFX there.

	/** Magic circle the stars pour out of: StarSpawnHeight above the field, shown from spawn until the field ends. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraComponent> StarCircleVFXComponent;

	/** The same circle laid on the ground, showing exactly how far the field hits. Shown alongside StarCircleVFXComponent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraComponent> GroundCircleVFXComponent;

	/** User float on both circles' NS that sets their size. None = leave the NS at its own size (match the hit radius by hand). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	FName CircleSizeParameter = TEXT("Floor_Size_Sprite");

	/**
	 * CircleSizeParameter = hit radius × this, so the drawn ring lands on the hit radius.
	 * = 2 / (outer ring radius ÷ texture half size). T_MagicCircle_astral (NS_WHNebula_Decal): 0.867 → 2.31.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float CircleSizePerRadius = 2.31f;

	/** User float on the circles' NS: how fast they grow from a point (1/seconds). Closing plays the same growth backwards. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	FName CircleGrowSpeedParameter = TEXT("Circle_Grow_Speed");

	/** User float on the circles' NS: particle age at which the closing ends. The NS keeps it huge (never closes) until set. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	FName CircleCloseAgeParameter = TEXT("Circle_Close_Age");

	/** Falling star, moved by code — use a moving-projectile system (e.g. Projectile_Small). Empty = no stars, so no damage either. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraSystem> StarVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.01"))
	float StarVFXScale = 1.0f;

	/** User float on StarVFX → multiplier of its default (e.g. Star_Line_Width, Size_Star). Sprites and ribbons ignore StarVFXScale. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	TMap<FName, float> StarParameterScales;

	/** Played where a star hits the ground or an enemy. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars")
	TObjectPtr<UNiagaraSystem> StarHitVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.01"))
	float StarHitVFXScale = 1.0f;

	/** StarHitVFX is switched off after this many seconds and fades out (the pack asset loops forever). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarHitVFXDuration = 0.5f;

	/** 별 하나가 떨어지기 시작할 때 그 별 아래 바닥에서 한 번 나는 소리. 너무 많이 겹치지 않게 하는 건 소리 에셋의 동시 재생 설정 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars|Sound")
	TObjectPtr<USoundBase> StarFallSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars|Sound")
	TObjectPtr<USoundAttenuation> StarFallSoundAttenuation;

	/** 별마다 이 범위에서 음높이를 무작위로 고른다 (같은 소리가 겹쳐도 덜 단조롭게) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars|Sound", meta = (ClampMin = "0.1"))
	float StarFallSoundPitchMin = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars|Sound", meta = (ClampMin = "0.1"))
	float StarFallSoundPitchMax = 1.1f;

	/** Enemies within this many cm of where a star hit take one hit of the damage GE (+ MassPerStarHit). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0.0"))
	float StarHitRadius = 100.0f;

	/** Stars dropped over the whole field, each at a random moment of FieldDuration and a random spot, so they are mid-fall at different heights. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Stars", meta = (ClampMin = "0"))
	int32 StarCount = 10;

	/** Stars start this high above the field, anywhere within StarSpawnRadius (× FieldScale) of its center. */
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
	int32 MassPerStarHit = 1;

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

	/** 폭발 범위 단계 1~10 (프로젝트 설정 WH Combat → Size Levels). 0 = BurstRadius 그대로 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd", ClampMin = "0", ClampMax = "10"))
	int32 BurstExplosionLevel = 0;

	/** Enemies inside the burst holding at least this much mass collapse on the spot. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	int32 BurstCollapseMinMass = 3;

	/** 타격 표(DT_WHDamage) 줄: 끝날 때 폭발. 비우면 DamageId */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	FName BurstDamageId;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd"))
	TObjectPtr<UNiagaraSystem> BurstVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bBurstOnEnd", ClampMin = "0.01"))
	float BurstVFXScale = 1.0f;

	/** 끝날 때 터지는 순간 그 자리에서 한 번. 감쇠는 FieldSoundAttenuation */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound", meta = (EditCondition = "bBurstOnEnd"))
	TObjectPtr<USoundBase> BurstSound;

private:
	struct FFallingStar
	{
		TWeakObjectPtr<UNiagaraComponent> VFX;
		FVector Location;
		float Speed = 0.0f;
	};

	void SpawnStar();

	/** Both circles shrink back to a point (the grow played backwards), then switch off. Once. */
	void CloseCircles();
	float GetCircleCloseSeconds() const;

	/** Time for a star to fall StarSpawnHeight under StarGravity, capped at StarMaxSpeed. */
	float GetStarFallSeconds() const;

	/** Moves Star by DeltaSeconds; returns false once it hit something (or was lost) and is done. */
	bool MoveStar(FFallingStar& Star, float DeltaSeconds);

	/** Server: one star hit at Location. */
	void DamageAroundStarHit(const FVector& Location);

	/** Picked by the server, arrives with the spawn so every machine drops the same stars. */
	UPROPERTY(Replicated)
	int32 StarSeed = 0;

	TArray<FFallingStar> FallingStars;
	/** Seconds after the field went live, sorted; SpawnStar walks through them with NextStarIndex. */
	TArray<float> StarSpawnTimes;
	/** Where each star (same index as StarSpawnTimes) starts, relative to the field center. */
	TArray<FVector2D> StarSpawnOffsets;
	int32 NextStarIndex = 0;
	float StarSpawnStartTime = 0.0f;

	float CircleOpenTime = 0.0f;
	bool bCirclesClosing = false;
	FTimerHandle CircleCloseTimerHandle;
	FTimerHandle PullTimerHandle;
	FTimerHandle StarSpawnTimerHandle;
};
