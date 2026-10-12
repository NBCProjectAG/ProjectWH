#include "WHDisappearingJumpPlatform.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AWHDisappearingJumpPlatform::AWHDisappearingJumpPlatform()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AWHDisappearingJumpPlatform::BeginPlay()
{
	// The base class applies visibility before starting the cycle. Keep delayed platforms hidden from that first update.
	bPhaseVisible = InitialActivationDelay <= 0.f;
	Super::BeginPlay();
}

void AWHDisappearingJumpPlatform::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHDisappearingJumpPlatform, bPhaseVisible);
}

bool AWHDisappearingJumpPlatform::ShouldShowPlatform() const
{
	return IsPlatformActive() && bPhaseVisible;
}

void AWHDisappearingJumpPlatform::OnOperationStarted()
{
	bPhaseVisible = InitialActivationDelay <= 0.f;
	ApplyPlatformVisibility();
	if (bPhaseVisible)
	{
		ScheduleNextPhase();
	}
	else
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AWHDisappearingJumpPlatform::ChangePhase,
			InitialActivationDelay, false);
	}
	ForceNetUpdate();
}

void AWHDisappearingJumpPlatform::OnOperationStopped()
{
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	bPhaseVisible = false;
	ApplyPlatformVisibility();
	ForceNetUpdate();
}

void AWHDisappearingJumpPlatform::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	Super::EndPlay(EndPlayReason);
}

void AWHDisappearingJumpPlatform::OnRep_PhaseVisible()
{
	ApplyPlatformVisibility();
}

void AWHDisappearingJumpPlatform::ChangePhase()
{
	bPhaseVisible = !bPhaseVisible;
	ApplyPlatformVisibility();
	ForceNetUpdate();
	ScheduleNextPhase();
}

void AWHDisappearingJumpPlatform::ScheduleNextPhase()
{
	const float Duration = bPhaseVisible ? VisibleDuration : HiddenDuration;
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AWHDisappearingJumpPlatform::ChangePhase,
		FMath::Max(Duration, 0.1f), false);
}
