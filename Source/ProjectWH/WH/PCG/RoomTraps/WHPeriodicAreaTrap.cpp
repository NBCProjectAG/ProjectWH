#include "WHPeriodicAreaTrap.h"

#include "TimerManager.h"

void AWHPeriodicAreaTrap::StartBehavior()
{
	if (InitialDelay > 0.f)
	{
		SetTrapPhase(EWHTrapPhase::Cooldown);
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHPeriodicAreaTrap::EnterWarning, InitialDelay, false);
	}
	else
	{
		EnterWarning();
	}
}

void AWHPeriodicAreaTrap::StopBehavior()
{
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
}

void AWHPeriodicAreaTrap::EnterWarning()
{
	SetTrapPhase(EWHTrapPhase::Warning);
	if (WarningDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHPeriodicAreaTrap::EnterActive, WarningDuration, false);
	}
	else
	{
		EnterActive();
	}
}

void AWHPeriodicAreaTrap::EnterActive()
{
	SetTrapPhase(EWHTrapPhase::Active);
	ApplyToOverlappingTargets();
	if (bRepeatDamageWhileActive)
	{
		const float Interval = FMath::Max(0.05f, DamageInterval);
		GetWorldTimerManager().SetTimer(DamageTimerHandle, this,
			&AWHPeriodicAreaTrap::ApplyToOverlappingTargets, Interval, true);
	}
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
		&AWHPeriodicAreaTrap::EnterCooldown, FMath::Max(0.05f, ActiveDuration), false);
}

void AWHPeriodicAreaTrap::EnterCooldown()
{
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	if (!bLoop)
	{
		StopTrap();
		return;
	}
	SetTrapPhase(EWHTrapPhase::Cooldown);
	if (CooldownDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHPeriodicAreaTrap::EnterWarning, CooldownDuration, false);
	}
	else
	{
		EnterWarning();
	}
}
