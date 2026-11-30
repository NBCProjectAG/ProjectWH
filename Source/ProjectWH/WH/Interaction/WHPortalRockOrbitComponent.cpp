#include "WHPortalRockOrbitComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"

UWHPortalRockOrbitComponent::UWHPortalRockOrbitComponent()
{
	SetMobility(EComponentMobility::Movable);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	PrimaryComponentTick.bCanEverTick = true;
	bTickInEditor = true;
}

void UWHPortalRockOrbitComponent::OnRegister()
{
	Super::OnRegister();
	if (IsTemplate())
	{
		return;
	}

	ClearInstances();
	RockTransforms.Reset();
	if (GetStaticMesh() && GetNetMode() != NM_DedicatedServer)
	{
		RockTransforms.SetNum(FMath::Clamp(RockCount, 1, 32));
		UpdateRockTransforms();
		AddInstances(RockTransforms, false, false, false);
	}
	SetComponentTickEnabled(!RockTransforms.IsEmpty());
}

void UWHPortalRockOrbitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetStaticMesh() || GetInstanceCount() != RockTransforms.Num() || RockTransforms.IsEmpty())
	{
		return;
	}
	ElapsedSeconds += DeltaTime;
	UpdateRockTransforms();
	BatchUpdateInstancesTransforms(0, RockTransforms, false, true, true);
}

void UWHPortalRockOrbitComponent::UpdateRockTransforms()
{
	const FBoxSphereBounds MeshBounds = GetStaticMesh()->GetBounds();
	const double Period = FMath::Max(OrbitPeriod, 1.f);
	const double Cycle = FMath::Fmod(ElapsedSeconds, Period) / Period;
	const double BaseScale = FMath::Max(RockDiameter, 1.f) / FMath::Max(2.0 * MeshBounds.SphereRadius, 1.0);
	for (int32 Index = 0; Index < RockTransforms.Num(); ++Index)
	{
		const double Variation = FMath::Sin(Index * 2.39);
		const double Spacing = (Index + 0.18 * Variation) / RockTransforms.Num();
		const double Angle = 2.0 * UE_DOUBLE_PI * (Spacing + Cycle + OrbitPhaseDegrees / 360.0);
		const FVector Center(OrbitRadii.X * FMath::Cos(Angle), OrbitRadii.Y * FMath::Sin(Angle), 3.0 * Variation);
		const double Size = BaseScale * (0.82 + 0.29 * Variation);
		const FVector Scale = FVector(1.0, 0.83 + 0.17 * Variation, 0.91) * Size;
		const FQuat Rotation = FRotator(Index * 29.0 + ElapsedSeconds * (5.0 + Variation),
			Index * 91.0 + ElapsedSeconds * 3.0, Index * 51.0 - ElapsedSeconds * 6.0).Quaternion();
		RockTransforms[Index] = FTransform(Rotation, Center - Rotation.RotateVector(MeshBounds.Origin * Scale), Scale);
	}
}
