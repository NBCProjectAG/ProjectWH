#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHTargetReticle.generated.h"

class UNiagaraComponent;

/**
 * AWHTargetReticle
 * Translucent ground marker shown while aiming a ground-targeted skill (e.g. Skill2's field grid).
 * Reused across elements (Fire/Ice/Cosmic) by swapping the Niagara System's color per-BP.
 */
UCLASS()
class PROJECTWH_API AWHTargetReticle : public AActor
{
	GENERATED_BODY()

public:
	AWHTargetReticle();

	/** Plays the "confirmed" glow/burst effect, then destroys itself after ConfirmEffectLifetime. */
	void Confirm();

	/** Sizes the marker to the hit radius of the field it previews (no-op when RadiusParameter is None). */
	void SetRadius(float InRadius);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Targeting")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** User float on the reticle NS that sets its size. None = keep the NS's own size. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	FName RadiusParameter;

	/** RadiusParameter = radius × this, so the drawn ring lands on the radius (see AWHCosmicField::CircleSizePerRadius). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting", meta = (ClampMin = "0.0"))
	float SizePerRadius = 2.31f;

	/** How long the reticle lingers after Confirm() to let the burst effect play out. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	float ConfirmEffectLifetime = 1.0f;

	/** Blueprint hook: swap the translucent aim material/particle for the confirmed glow/burst look. */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Targeting")
	void OnConfirmed();

private:
	void ApplyRadius();

	float Radius = 0.0f;
};
