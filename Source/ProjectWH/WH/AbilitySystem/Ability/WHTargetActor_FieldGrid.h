#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetActor.h"
#include "WHTargetActor_FieldGrid.generated.h"

class AWHTargetReticle;

/**
 * AWHTargetActor_FieldGrid
 * Ground-targeting cursor for placement skills (e.g. Skill2's persistent field). Starts a grid of
 * NumFields translucent markers in front of the caster; while active, WASD (redirected by
 * AWHCharacter::Input_Move) nudges the whole grid across the ground instead of moving the character.
 * On confirm (same button as basic attack), sends the grid center + facing back to the ability so it
 * can deterministically recompute the same grid server-side and spawn the real gameplay actors there.
 */
UCLASS(NotPlaceable)
class PROJECTWH_API AWHTargetActor_FieldGrid : public AGameplayAbilityTargetActor
{
	GENERATED_BODY()

public:
	AWHTargetActor_FieldGrid();

	virtual void StartTargeting(UGameplayAbility* Ability) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ConfirmTargetingAndContinue() override;
	virtual void CancelTargeting() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** How many field markers to place (1/2/4/8, from the caster's ProjectileCount attribute). Set before StartTargeting. */
	void SetNumFields(int32 InNumFields) { NumFields = FMath::Max(1, InNumFields); }

	/** Replaces the default reticle (e.g. the caster's element look). Set before StartTargeting; null keeps the default. */
	void SetReticleClass(TSubclassOf<AWHTargetReticle> InReticleClass);

	/** Hit radius of the field being placed, so each reticle is drawn at that size. Set before StartTargeting. */
	void SetReticleRadius(float InRadius) { ReticleRadius = InRadius; }

	/** Shifts the grid's ground center by InputVector (X=right, Y=forward, camera-relative), re-snapped to the ground each move. Called every frame WASD is held. */
	void MoveCenter(const FVector2D& InputVector, float DeltaSeconds);

	/** Given a center/forward/right and the same NumFields, returns the same grid this actor previews. Used by the ability to recompute spawn locations from the confirmed target data. */
	static void ComputeGridWorldLocations(int32 InNumFields, float InGridSpacing, const FVector& CenterLocation, const FVector& Forward, const FVector& Right, TArray<FVector>& OutLocations);

	float GetGridSpacing() const { return GridSpacing; }

protected:
	/** Reticle actor spawned per grid cell to preview placement (BP picks the actual VFX/material). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	TSubclassOf<AWHTargetReticle> ReticleClassToSpawn;

	/** Distance between adjacent grid cells. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	float GridSpacing = 150.0f;

	/** How far in front of the caster the grid starts. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	float InitialForwardDistance = 300.0f;

	/** WASD cursor movement speed, in units/second. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	float CursorMoveSpeed = 400.0f;

	/** How far above the current ground the cursor may step up in one move (curbs, stairs). Anything taller is a wall. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxStepUpHeight = 50.0f;

	/** How far below the current ground the cursor may drop in one move (ledges, pits). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxStepDownHeight = 500.0f;

private:
	void GetAimBasis(FVector& OutForward, FVector& OutRight) const;
	/** Walkable floor under Location within the step range, or false (wall, ceiling, steep slope, nothing below) */
	bool SnapToGround(const FVector& Location, FVector& OutGround) const;
	/** Moves CenterLocation by Delta along walkable ground; blocked by walls, slides along them on the free axis */
	void TryMoveCenter(const FVector& Delta);
	bool TryMoveCenterOnce(const FVector& Delta);
	void UpdateReticlePositions() const;
	void DestroyReticles();

	int32 NumFields = 1;
	float ReticleRadius = 0.0f;
	FVector CenterLocation = FVector::ZeroVector;

	UPROPERTY()
	TArray<TObjectPtr<AWHTargetReticle>> Reticles;
};
