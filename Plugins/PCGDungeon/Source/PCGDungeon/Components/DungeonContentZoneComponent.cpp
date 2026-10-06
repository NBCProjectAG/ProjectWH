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

UDungeonContentZoneComponent::UDungeonContentZoneComponent()
{
	// Pure placement marker — no physical presence.
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetHiddenInGame(true);
}
