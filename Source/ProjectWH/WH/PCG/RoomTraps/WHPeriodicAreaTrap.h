#pragma once

#include "CoreMinimal.h"
#include "WHRoomTrapBase.h"
#include "WHPeriodicAreaTrap.generated.h"

/** Repeats warning, active damage, and cooldown phases. Suitable for spikes or fire bursts. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHPeriodicAreaTrap : public AWHRoomTrapBase
{
	GENERATED_BODY()

protected:
	virtual void StartBehavior() override;
	virtual void StopBehavior() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.0"))
	float InitialDelay = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.0"))
	float WarningDuration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.05"))
	float ActiveDuration = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (ClampMin = "0.0"))
	float CooldownDuration = 2.f;

	/** False: one hit at activation. True: repeat damage while active. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing")
	bool bRepeatDamageWhileActive = false;

	/** Keep checking occupants while active, but damage each target only once per activation. Useful for spikes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing", meta = (EditCondition = "bRepeatDamageWhileActive"))
	bool bDamageOncePerActivation = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing",
		meta = (ClampMin = "0.05", EditCondition = "bRepeatDamageWhileActive"))
	float DamageInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Timing")
	bool bLoop = true;

private:
	void EnterWarning();
	void EnterActive();
	void EnterCooldown();
	void ApplyDamageTick();

	FTimerHandle PhaseTimerHandle;
	FTimerHandle DamageTimerHandle;
	TSet<TWeakObjectPtr<AActor>> DamagedTargets;
};
