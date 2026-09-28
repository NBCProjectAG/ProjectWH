#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHTargetReticle.generated.h"

class UNiagaraComponent;

/**
 * AWHTargetReticle
 * Translucent ground marker shown while aiming a ground-targeted skill (e.g. Skill2's field grid).
 * Reused across elements (Fire/Ice/Lightning) by swapping the Niagara System's color per-BP.
 */
UCLASS()
class PROJECTWH_API AWHTargetReticle : public AActor
{
	GENERATED_BODY()

public:
	AWHTargetReticle();

	/** Plays the "confirmed" glow/burst effect, then destroys itself after ConfirmEffectLifetime. */
	void Confirm();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Targeting")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** How long the reticle lingers after Confirm() to let the burst effect play out. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Targeting")
	float ConfirmEffectLifetime = 1.0f;

	/** Blueprint hook: swap the translucent aim material/particle for the confirmed glow/burst look. */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Targeting")
	void OnConfirmed();
};
