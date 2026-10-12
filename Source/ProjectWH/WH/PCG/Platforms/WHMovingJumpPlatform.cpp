#include "WHMovingJumpPlatform.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

AWHMovingJumpPlatform::AWHMovingJumpPlatform()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetNetUpdateFrequency(30.f);
}

void AWHMovingJumpPlatform::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHMovingJumpPlatform, HomeLocation);
	DOREPLIFETIME(AWHMovingJumpPlatform, HomeRotation);
	DOREPLIFETIME(AWHMovingJumpPlatform, MotionStartServerTime);
	DOREPLIFETIME(AWHMovingJumpPlatform, bMotionRunning);
}

void AWHMovingJumpPlatform::OnOperationStarted()
{
	if (!bHasHome)
	{
		HomeLocation = GetActorLocation();
		HomeRotation = GetActorRotation();
		bHasHome = true;
	}
	MotionStartServerTime = GetServerTime() - TravelTime;
	bMotionRunning = true;
	SetActorTickEnabled(true);
	ForceNetUpdate();
}

void AWHMovingJumpPlatform::OnOperationStopped()
{
	bMotionRunning = false;
	SetActorTickEnabled(false);
	ForceNetUpdate();
}

void AWHMovingJumpPlatform::OnRep_MotionRunning()
{
	SetActorTickEnabled(bMotionRunning);
}

float AWHMovingJumpPlatform::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
}

void AWHMovingJumpPlatform::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bMotionRunning)
	{
		return;
	}

	const FVector WorldOffset = HomeRotation.RotateVector(TravelOffset);
	const float Distance = WorldOffset.Size();
	if (Distance <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float LegTime = Distance / FMath::Max(MoveSpeed, 1.f);
	const float PauseTime = FMath::Max(EndPause, 0.f);
	const float CycleTime = 2.f * (LegTime + PauseTime);
	TravelTime = FMath::Max(0.f, GetServerTime() - MotionStartServerTime);
	const float CyclePosition = FMath::Fmod(TravelTime, CycleTime);

	float Alpha = 0.f;
	if (CyclePosition < LegTime)
	{
		Alpha = CyclePosition / LegTime;
	}
	else if (CyclePosition < LegTime + PauseTime)
	{
		Alpha = 1.f;
	}
	else if (CyclePosition < 2.f * LegTime + PauseTime)
	{
		Alpha = 1.f - (CyclePosition - LegTime - PauseTime) / LegTime;
	}

	// Both worlds update the movement base before character movement; the server alone resolves blocking hits.
	const FVector TargetLocation = HomeLocation + WorldOffset * Alpha;
	if (!HasAuthority())
	{
		SetActorLocation(TargetLocation);
		return;
	}

	FHitResult BlockingHit;
	SetActorLocation(TargetLocation, true, &BlockingHit);
	if (BlockingHit.bBlockingHit && !bBlockedPathReported)
	{
		bBlockedPathReported = true;
		UE_LOG(LogTemp, Warning, TEXT("[WHMovingJumpPlatform] %s path blocked by %s. Check Travel Offset and room geometry."),
			*GetName(), *GetNameSafe(BlockingHit.GetActor()));
	}
}
