#include "WHRotatingJumpPlatform.h"

AWHRotatingJumpPlatform::AWHRotatingJumpPlatform()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AWHRotatingJumpPlatform::OnOperationStarted()
{
	SetActorTickEnabled(true);
}

void AWHRotatingJumpPlatform::OnOperationStopped()
{
	SetActorTickEnabled(false);
}

void AWHRotatingJumpPlatform::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		AddActorLocalRotation(RotationRate * DeltaSeconds);
	}
}
