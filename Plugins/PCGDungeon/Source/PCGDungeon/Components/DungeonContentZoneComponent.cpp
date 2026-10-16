#include "Components/DungeonContentZoneComponent.h"

bool UDungeonContentZoneComponent::FindSpawnPoint(const FRandomStream& RandomStream, float ClearanceRadius,
	int32 MaxAttempts, float FloorSearchDepth, FVector& OutPoint) const
{
	if (!GetWorld() || !GetOwner())
	{
		return false;
	}

	const FVector Extent = GetUnscaledBoxExtent();
	const FTransform& ZoneTransform = GetComponentTransform();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DungeonContentSpawn), false);
	const FCollisionShape Clearance = FCollisionShape::MakeSphere(ClearanceRadius);
	constexpr float MaxFloorHeightOffset = 30.f;
	const float RoomFloorZ = GetOwner()->GetActorLocation().Z;
	const float MinFloorZ = bAllowElevatedFloor
		? Bounds.Origin.Z - Bounds.BoxExtent.Z - MaxFloorHeightOffset
		: RoomFloorZ - MaxFloorHeightOffset;
	const float MaxFloorZ = bAllowElevatedFloor
		? Bounds.Origin.Z + Bounds.BoxExtent.Z + MaxFloorHeightOffset
		: RoomFloorZ + MaxFloorHeightOffset;

	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		const FVector Local(RandomStream.FRandRange(-Extent.X, Extent.X), RandomStream.FRandRange(-Extent.Y, Extent.Y), 0.f);
		const FVector Top = ZoneTransform.TransformPosition(Local + FVector(0.f, 0.f, Extent.Z));
		const FVector Bottom = ZoneTransform.TransformPosition(Local - FVector(0.f, 0.f, Extent.Z))
			- FVector(0.f, 0.f, FloorSearchDepth);

		FHitResult FloorHit;
		if (!GetWorld()->LineTraceSingleByChannel(FloorHit, Top, Bottom, ECC_Visibility, QueryParams)
			|| FloorHit.ImpactPoint.Z < MinFloorZ || FloorHit.ImpactPoint.Z > MaxFloorZ)
		{
			continue;
		}

		const FVector ClearanceCenter = FloorHit.ImpactPoint + FVector(0.f, 0.f, ClearanceRadius + 2.f);
		if (GetWorld()->OverlapBlockingTestByChannel(ClearanceCenter, FQuat::Identity, ECC_Pawn, Clearance, QueryParams))
		{
			continue;
		}

		OutPoint = FloorHit.ImpactPoint;
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("No clear floor found in content zone %s on %s after %d attempts"),
		*GetName(), *GetNameSafe(GetOwner()), MaxAttempts);
	return false;
}

bool UDungeonContentZoneComponent::FindWallSpawnTransform(const FRandomStream& RandomStream,
	float ClearanceRadius, int32 MaxAttempts, FTransform& OutTransform) const
{
	if (!GetWorld() || !GetOwner() || TrapPlacementSurface != EDungeonTrapPlacementSurface::Wall)
	{
		return false;
	}

	const FVector Extent = GetUnscaledBoxExtent();
	const FTransform& ZoneTransform = GetComponentTransform();
	const FVector InwardAxis = GetComponentQuat().GetForwardVector().GetSafeNormal2D();
	if (InwardAxis.IsNearlyZero())
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DungeonWallTrapSpawn), false);
	const FCollisionShape Clearance = FCollisionShape::MakeSphere(ClearanceRadius);
	constexpr float MaxWallNormalZ = 0.65f;
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		const float LocalY = RandomStream.FRandRange(-Extent.Y, Extent.Y);
		const float LocalZ = RandomStream.FRandRange(-Extent.Z, Extent.Z);
		const FVector TraceStart = ZoneTransform.TransformPosition(FVector(Extent.X, LocalY, LocalZ));
		const FVector OuterFace = ZoneTransform.TransformPosition(FVector(-Extent.X, LocalY, LocalZ));
		const FVector TraceEnd = OuterFace - InwardAxis * FMath::Max(0.f, WallSearchDepth);

		FHitResult WallHit;
		if (!GetWorld()->LineTraceSingleByChannel(WallHit, TraceStart, TraceEnd, ECC_Visibility, QueryParams)
			|| FMath::Abs(WallHit.ImpactNormal.Z) > MaxWallNormalZ)
		{
			continue;
		}

		const FVector WallInward = WallHit.ImpactNormal.GetSafeNormal2D();
		if (FVector::DotProduct(WallInward, InwardAxis) < 0.5f)
		{
			continue;
		}

		const FVector SpawnPoint = WallHit.ImpactPoint + WallInward * FMath::Max(0.f, WallSurfaceOffset);
		const FVector ClearanceCenter = SpawnPoint + WallInward * (ClearanceRadius + 2.f);
		if (GetWorld()->OverlapBlockingTestByChannel(ClearanceCenter, FQuat::Identity,
			ECC_Pawn, Clearance, QueryParams))
		{
			continue;
		}

		OutTransform = FTransform(FRotator(0.f, WallInward.Rotation().Yaw, 0.f), SpawnPoint);
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("No suitable wall found in trap zone %s on %s after %d attempts; point local +X into the room and check wall collision"),
		*GetName(), *GetNameSafe(GetOwner()), MaxAttempts);
	return false;
}

UDungeonContentZoneComponent::UDungeonContentZoneComponent()
{
	// Pure placement marker — no physical presence.
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetHiddenInGame(true);
}
