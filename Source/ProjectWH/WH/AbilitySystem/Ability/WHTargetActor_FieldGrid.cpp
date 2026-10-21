#include "WHTargetActor_FieldGrid.h"
#include "WH/Combat/WHTargetReticle.h"
#include "WH/Characters/WHCharacter.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "ProjectWH.h"

namespace
{
	/** Reticles are flat ground decals: lift them off the floor or they z-fight with it and flicker */
	const FVector ReticleGroundOffset(0.0f, 0.0f, 2.0f);
}

AWHTargetActor_FieldGrid::AWHTargetActor_FieldGrid()
{
	PrimaryActorTick.bCanEverTick = true;
	ShouldProduceTargetDataOnServer = false;
}

void AWHTargetActor_FieldGrid::ComputeGridWorldLocations(
	int32 InNumFields,
	float InGridSpacing,
	const FVector& CenterLocationIn,
	const FVector& Forward,
	const FVector& Right,
	TArray<FVector>& OutLocations)
{
	OutLocations.Reset();

	// Grid grows: 1 -> widen to 2 columns -> add a 2nd row (2x2) -> widen to 4 columns (2x4).
	int32 Rows = 1;
	int32 Cols = 1;
	switch (InNumFields)
	{
	case 2: Rows = 1; Cols = 2; break;
	case 4: Rows = 2; Cols = 2; break;
	case 8: Rows = 2; Cols = 4; break;
	default: Rows = 1; Cols = 1; break;
	}

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const float ForwardOffset = (Row - (Rows - 1) / 2.0f) * InGridSpacing;
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			const float RightOffset = (Col - (Cols - 1) / 2.0f) * InGridSpacing;
			OutLocations.Add(CenterLocationIn + Forward * ForwardOffset + Right * RightOffset);
		}
	}
}

void AWHTargetActor_FieldGrid::GetAimBasis(FVector& OutForward, FVector& OutRight) const
{
	FRotator ViewRotation = FRotator::ZeroRotator;
	if (PrimaryPC)
	{
		ViewRotation = PrimaryPC->GetControlRotation();
	}

	const FRotator FlatRotation(0.f, ViewRotation.Yaw, 0.f);
	OutForward = FlatRotation.Vector();
	OutRight = FRotationMatrix(FlatRotation).GetUnitAxis(EAxis::Y);
}

bool AWHTargetActor_FieldGrid::SnapToGround(const FVector& Location, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams QueryParams;
	float WalkableFloorZ = 0.7f;
	if (const ACharacter* Character = PrimaryPC ? Cast<ACharacter>(PrimaryPC->GetPawn()) : nullptr)
	{
		QueryParams.AddIgnoredActor(Character);
		WalkableFloorZ = Character->GetCharacterMovement()->GetWalkableFloorZ();
	}

	const FVector TraceStart = Location + FVector(0.f, 0.f, MaxStepUpHeight);
	const FVector TraceEnd = Location - FVector(0.f, 0.f, MaxStepDownHeight);

	// A trace that starts inside a wall reports a hit at its own start point; taking that as ground
	// made the cursor climb walls one step per frame. Only real walkable floors count.
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, QueryParams)
		&& !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= WalkableFloorZ)
	{
		OutGround = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool AWHTargetActor_FieldGrid::TryMoveCenterOnce(const FVector& Delta)
{
	UWorld* World = GetWorld();
	FVector Ground;
	if (!World || Delta.IsNearlyZero() || !SnapToGround(CenterLocation + Delta, Ground))
	{
		return false;
	}

	// Don't pass through a wall to the floor on its other side
	FCollisionQueryParams QueryParams;
	if (PrimaryPC && PrimaryPC->GetPawn())
	{
		QueryParams.AddIgnoredActor(PrimaryPC->GetPawn());
	}
	const FVector StepUp(0.f, 0.f, MaxStepUpHeight);
	if (World->LineTraceTestByChannel(CenterLocation + StepUp, Ground + StepUp, ECC_Visibility, QueryParams))
	{
		return false;
	}

	CenterLocation = Ground;
	return true;
}

void AWHTargetActor_FieldGrid::TryMoveCenter(const FVector& Delta)
{
	if (!TryMoveCenterOnce(Delta) && !TryMoveCenterOnce(FVector(Delta.X, 0.f, 0.f)))
	{
		TryMoveCenterOnce(FVector(0.f, Delta.Y, 0.f));
	}
}

void AWHTargetActor_FieldGrid::SetReticleClass(TSubclassOf<AWHTargetReticle> InReticleClass)
{
	if (InReticleClass)
	{
		ReticleClassToSpawn = InReticleClass;
	}
}

void AWHTargetActor_FieldGrid::UpdateReticlePositions() const
{
	if (Reticles.Num() == 0)
	{
		return;
	}

	FVector Forward, Right;
	GetAimBasis(Forward, Right);

	TArray<FVector> GridLocations;
	ComputeGridWorldLocations(NumFields, GridSpacing, CenterLocation, Forward, Right, GridLocations);

	for (int32 i = 0; i < GridLocations.Num() && i < Reticles.Num(); ++i)
	{
		if (Reticles[i])
		{
			Reticles[i]->SetActorLocation(GridLocations[i] + ReticleGroundOffset);
		}
	}
}

void AWHTargetActor_FieldGrid::MoveCenter(const FVector2D& InputVector, float DeltaSeconds)
{
	FVector Forward, Right;
	GetAimBasis(Forward, Right);

	const FVector Delta = (Forward * InputVector.Y + Right * InputVector.X) * CursorMoveSpeed * DeltaSeconds;
	TryMoveCenter(Delta);

	UE_LOG(LogProjectWHGAS, Verbose, TEXT("WHTargetActor_FieldGrid::MoveCenter: Input=%s Delta=%s -> CenterLocation=%s"),
		*InputVector.ToString(), *Delta.ToString(), *CenterLocation.ToString());

	UpdateReticlePositions();
}

void AWHTargetActor_FieldGrid::StartTargeting(UGameplayAbility* Ability)
{
	Super::StartTargeting(Ability);

	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::StartTargeting: ENTER (PrimaryPC=%s, NumFields=%d, ReticleClassToSpawn=%s)"),
		*GetNameSafe(PrimaryPC), NumFields, *GetNameSafe(ReticleClassToSpawn.Get()));

	UWorld* World = GetWorld();
	AWHCharacter* Character = PrimaryPC ? Cast<AWHCharacter>(PrimaryPC->GetPawn()) : nullptr;
	if (!World || !ReticleClassToSpawn || !Character)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("WHTargetActor_FieldGrid::StartTargeting: aborted (World=%d, ReticleClassToSpawn=%s, Character=%d) — CenterLocation stays at default, confirming now would spawn at the origin!"),
			World != nullptr, *GetNameSafe(ReticleClassToSpawn.Get()), Character != nullptr);
		return;
	}

	Character->SetActiveFieldTargetActor(this);

	// Start under the caster's feet, then walk the cursor forward like a WASD move so a wall in front stops it
	const FVector Feet = Character->GetActorLocation() - FVector(0.f, 0.f, Character->GetSimpleCollisionHalfHeight());
	if (!SnapToGround(Feet, CenterLocation))
	{
		CenterLocation = Feet;
	}
	TryMoveCenter(Character->GetActorForwardVector() * InitialForwardDistance);

	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::StartTargeting: Character=%s CharacterLoc=%s -> CenterLocation=%s"),
		*Character->GetName(), *Character->GetActorLocation().ToString(), *CenterLocation.ToString());

	FVector Forward, Right;
	GetAimBasis(Forward, Right);

	TArray<FVector> GridLocations;
	ComputeGridWorldLocations(NumFields, GridSpacing, CenterLocation, Forward, Right, GridLocations);

	for (const FVector& Location : GridLocations)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWHTargetReticle* Reticle = World->SpawnActor<AWHTargetReticle>(ReticleClassToSpawn, Location + ReticleGroundOffset, FRotator::ZeroRotator, SpawnParams))
		{
			UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::StartTargeting: spawned reticle %s at %s"), *Reticle->GetName(), *Location.ToString());
			Reticle->SetRadius(ReticleRadius);
			Reticles.Add(Reticle);
		}
		else
		{
			UE_LOG(LogProjectWHGAS, Warning, TEXT("WHTargetActor_FieldGrid::StartTargeting: reticle SpawnActor FAILED at %s"), *Location.ToString());
		}
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::StartTargeting: EXIT (spawned %d/%d reticles)"), Reticles.Num(), GridLocations.Num());
}

void AWHTargetActor_FieldGrid::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Position only changes via MoveCenter (WASD), but re-applying every tick keeps the grid's
	// orientation in sync as the player turns the camera while holding the cursor still.
	UpdateReticlePositions();
}

void AWHTargetActor_FieldGrid::ConfirmTargetingAndContinue()
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::ConfirmTargetingAndContinue: ENTER (CenterLocation=%s, ReticleCount=%d, IsConfirmTargetingAllowed=%d)"),
		*CenterLocation.ToString(), Reticles.Num(), IsConfirmTargetingAllowed());

	if (!IsConfirmTargetingAllowed())
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("WHTargetActor_FieldGrid::ConfirmTargetingAndContinue: aborted (IsConfirmTargetingAllowed=false)"));
		return;
	}

	FVector Forward, Right;
	GetAimBasis(Forward, Right);

	for (AWHTargetReticle* Reticle : Reticles)
	{
		if (Reticle)
		{
			Reticle->Confirm();
		}
	}
	Reticles.Reset();

	// Only the center + facing travels over the network; the ability recomputes the identical grid
	// from these two values (same NumFields, same ComputeGridWorldLocations), so we never need to
	// replicate an arbitrary-length location array.
	FGameplayAbilityTargetDataHandle Handle;
	FGameplayAbilityTargetData_LocationInfo* LocationData = new FGameplayAbilityTargetData_LocationInfo();
	LocationData->TargetLocation.LiteralTransform = FTransform(Forward.Rotation(), CenterLocation);
	Handle.Add(LocationData);

	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::ConfirmTargetingAndContinue: broadcasting TargetDataReadyDelegate (Location=%s, ForwardRotation=%s)"),
		*CenterLocation.ToString(), *Forward.Rotation().ToString());

	TargetDataReadyDelegate.Broadcast(Handle);
}

void AWHTargetActor_FieldGrid::CancelTargeting()
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::CancelTargeting: ENTER (ReticleCount=%d)"), Reticles.Num());
	DestroyReticles();
	Super::CancelTargeting();
}

void AWHTargetActor_FieldGrid::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("WHTargetActor_FieldGrid::EndPlay: ENTER (Reason=%d)"), static_cast<int32>(EndPlayReason));

	if (AWHCharacter* Character = PrimaryPC ? Cast<AWHCharacter>(PrimaryPC->GetPawn()) : nullptr)
	{
		Character->SetActiveFieldTargetActor(nullptr);
	}

	Super::EndPlay(EndPlayReason);
}

void AWHTargetActor_FieldGrid::DestroyReticles()
{
	for (AWHTargetReticle* Reticle : Reticles)
	{
		if (Reticle)
		{
			Reticle->Destroy();
		}
	}
	Reticles.Reset();
}
