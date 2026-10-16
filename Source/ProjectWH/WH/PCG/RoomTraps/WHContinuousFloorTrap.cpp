#include "WHContinuousFloorTrap.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

AWHContinuousFloorTrap::AWHContinuousFloorTrap()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AWHContinuousFloorTrap::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		EffectBounds->OnComponentBeginOverlap.AddDynamic(this, &AWHContinuousFloorTrap::HandleTargetEntered);
	}
}

void AWHContinuousFloorTrap::StartBehavior()
{
	LastDamageTimes.Reset();
	if (WarningDuration > 0.f)
	{
		SetTrapPhase(EWHTrapPhase::Warning);
		GetWorldTimerManager().SetTimer(WarningTimerHandle, this,
			&AWHContinuousFloorTrap::EnterActive, WarningDuration, false);
	}
	else
	{
		EnterActive();
	}
}

void AWHContinuousFloorTrap::EnterActive()
{
	SetTrapPhase(EWHTrapPhase::Active);
	if (bDamageOnEntry)
	{
		DamageOccupants();
	}
	const float Interval = FMath::Max(0.05f, DamageInterval);
	GetWorldTimerManager().SetTimer(DamageTimerHandle, this,
		&AWHContinuousFloorTrap::DamageOccupants, Interval, true);
}

void AWHContinuousFloorTrap::StopBehavior()
{
	GetWorldTimerManager().ClearTimer(WarningTimerHandle);
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	LastDamageTimes.Reset();
}

void AWHContinuousFloorTrap::HandleTargetEntered(UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (bDamageOnEntry && TrapPhase == EWHTrapPhase::Active)
	{
		TryDamageTarget(OtherActor);
	}
}

void AWHContinuousFloorTrap::DamageOccupants()
{
	if (!HasAuthority() || TrapPhase != EWHTrapPhase::Active)
	{
		return;
	}
	for (auto It = LastDamageTimes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	TArray<AActor*> Targets;
	EffectBounds->GetOverlappingActors(Targets, APawn::StaticClass());
	for (AActor* Target : Targets)
	{
		TryDamageTarget(Target);
	}
}

void AWHContinuousFloorTrap::TryDamageTarget(AActor* Target)
{
	if (!IsTargetEligible(Target))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* Last = LastDamageTimes.Find(Target);
		Last && Now - *Last < FMath::Max(0.05f, DamageInterval) - KINDA_SMALL_NUMBER)
	{
		return;
	}
	if (ApplyTrapEffect(Target))
	{
		LastDamageTimes.Add(Target, Now);
	}
}
