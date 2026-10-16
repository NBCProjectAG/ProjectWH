#include "WHPeriodicAreaTrap.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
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
	DamagedTargets.Reset();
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
	DamagedTargets.Reset();
	ApplyDamageTick();
	if (bRepeatDamageWhileActive)
	{
		const float Interval = FMath::Max(0.05f, DamageInterval);
		GetWorldTimerManager().SetTimer(DamageTimerHandle, this,
			&AWHPeriodicAreaTrap::ApplyDamageTick, Interval, true);
	}
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
		&AWHPeriodicAreaTrap::EnterCooldown, FMath::Max(0.05f, ActiveDuration), false);
}

void AWHPeriodicAreaTrap::ApplyDamageTick()
{
	if (!HasAuthority() || GetTrapPhase() != EWHTrapPhase::Active)
	{
		return;
	}
	if (!bDamageOncePerActivation)
	{
		ApplyToOverlappingTargets();
		return;
	}

	TArray<AActor*> Targets;
	EffectBounds->GetOverlappingActors(Targets, APawn::StaticClass());
	for (AActor* Target : Targets)
	{
		const TWeakObjectPtr<AActor> WeakTarget(Target);
		if (IsValid(Target) && !DamagedTargets.Contains(WeakTarget) && ApplyTrapEffect(Target))
		{
			DamagedTargets.Add(WeakTarget);
		}
	}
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
