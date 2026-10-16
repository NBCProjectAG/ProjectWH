#include "WHArrowLauncherTrap.h"

#include "WHTrapArrowProjectile.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

AWHArrowLauncherTrap::AWHArrowLauncherTrap()
{
	EffectBounds->SetBoxExtent(FVector(30.f, 30.f, 80.f));
	Muzzle = CreateDefaultSubobject<UArrowComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(RootComponent);
	Muzzle->SetRelativeLocation(FVector(80.f, 0.f, 80.f));
	Muzzle->SetHiddenInGame(true);
	ProjectileClass = AWHTrapArrowProjectile::StaticClass();
}

bool AWHArrowLauncherTrap::HandleProjectileHit(AActor* Target)
{
	return ApplyTrapEffect(Target);
}

void AWHArrowLauncherTrap::StartBehavior()
{
	if (InitialDelay > 0.f)
	{
		SetTrapPhase(EWHTrapPhase::Cooldown);
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHArrowLauncherTrap::EnterWarning, InitialDelay, false);
	}
	else
	{
		EnterWarning();
	}
}

void AWHArrowLauncherTrap::StopBehavior()
{
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	GetWorldTimerManager().ClearTimer(ShotTimerHandle);
	for (const TWeakObjectPtr<AWHTrapArrowProjectile>& Arrow : SpawnedArrows)
	{
		if (Arrow.IsValid())
		{
			Arrow->Destroy();
		}
	}
	SpawnedArrows.Reset();
	FiredShots = 0;
}

void AWHArrowLauncherTrap::EnterWarning()
{
	SetTrapPhase(EWHTrapPhase::Warning);
	if (WarningDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHArrowLauncherTrap::EnterActive, WarningDuration, false);
	}
	else
	{
		EnterActive();
	}
}

void AWHArrowLauncherTrap::EnterActive()
{
	SetTrapPhase(EWHTrapPhase::Active);
	FiredShots = 0;
	FireNextArrow();
	const int32 ShotCount = FMath::Max(1, ShotsPerVolley);
	const float ShotSpacing = FMath::Max(0.05f, TimeBetweenShots);
	if (ShotCount > 1)
	{
		GetWorldTimerManager().SetTimer(ShotTimerHandle, this,
			&AWHArrowLauncherTrap::FireNextArrow, ShotSpacing, true);
	}
	const float VolleyLifetime = (ShotCount - 1) * ShotSpacing + FMath::Max(0.05f, ProjectileLifetime);
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
		&AWHArrowLauncherTrap::EnterCooldown, FMath::Max(0.05f, FMath::Max(ActiveDuration, VolleyLifetime)), false);
}

void AWHArrowLauncherTrap::FireNextArrow()
{
	if (!HasAuthority() || GetTrapPhase() != EWHTrapPhase::Active || FiredShots >= FMath::Max(1, ShotsPerVolley))
	{
		GetWorldTimerManager().ClearTimer(ShotTimerHandle);
		return;
	}
	++FiredShots;
	if (ProjectileClass)
	{
		SpawnedArrows.RemoveAll([](const TWeakObjectPtr<AWHTrapArrowProjectile>& Arrow)
		{
			return !Arrow.IsValid();
		});
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWHTrapArrowProjectile* Arrow = GetWorld()->SpawnActor<AWHTrapArrowProjectile>(
			ProjectileClass, Muzzle->GetComponentTransform(), Params))
		{
			Arrow->Configure(this, ProjectileSpeed, ProjectileLifetime);
			SpawnedArrows.Add(Arrow);
		}
	}
	if (FiredShots >= FMath::Max(1, ShotsPerVolley))
	{
		GetWorldTimerManager().ClearTimer(ShotTimerHandle);
	}
}

void AWHArrowLauncherTrap::EnterCooldown()
{
	GetWorldTimerManager().ClearTimer(ShotTimerHandle);
	if (!bLoop)
	{
		StopTrap();
		return;
	}
	SetTrapPhase(EWHTrapPhase::Cooldown);
	if (CooldownDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this,
			&AWHArrowLauncherTrap::EnterWarning, CooldownDuration, false);
	}
	else
	{
		EnterWarning();
	}
}
