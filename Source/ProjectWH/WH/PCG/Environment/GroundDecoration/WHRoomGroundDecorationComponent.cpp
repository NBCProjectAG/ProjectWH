#include "WHRoomGroundDecorationComponent.h"

#include "WHRoomGroundDecorationPreset.h"
#include "Components/DecalComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Connectors/DungeonPortal.h"
#include "Components/DungeonPortalPointComponent.h"
#include "Net/UnrealNetwork.h"
#include "Rooms/DungeonRoomBase.h"

namespace
{
	const FName FloorTag(TEXT("DecorFloor"));
	const FName ExclusionTag(TEXT("NoGroundDecoration"));
	const FName GroundDecorationGeneratedTag(TEXT("WHGroundDecorationGenerated"));
}

UWHRoomGroundDecorationComponent::UWHRoomGroundDecorationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWHRoomGroundDecorationComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHRoomGroundDecorationComponent, DecorationSeed);
}

void UWHRoomGroundDecorationComponent::OnDungeonRoomPlaced_Implementation(int32 DungeonSeed, int32 RoomId)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority()) return;
	// Reserve INDEX_NONE for the uninitialized replicated value.
	DecorationSeed = static_cast<int32>(HashCombine(GetTypeHash(DungeonSeed), GetTypeHash(RoomId)) & 0x7fffffff);
	GenerateDecoration(DecorationSeed);
	Owner->ForceNetUpdate();
}

void UWHRoomGroundDecorationComponent::OnRep_DecorationSeed()
{
	if (DecorationSeed != INDEX_NONE) GenerateDecoration(DecorationSeed);
}

void UWHRoomGroundDecorationComponent::PreviewDecoration()
{
	GenerateDecoration(PreviewSeed);
}

void UWHRoomGroundDecorationComponent::ClearDecoration()
{
	AActor* Owner = GetOwner();
	if (!Owner) return;
	TArray<UActorComponent*> Components;
	Owner->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (Component && Component->ComponentHasTag(GroundDecorationGeneratedTag)) Component->DestroyComponent();
	}
}

bool UWHRoomGroundDecorationComponent::TraceFloor(UStaticMeshComponent* Floor, const FVector2D& XY, FHitResult& Hit) const
{
	if (!Floor || Floor->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return false;
	const FBox Bounds = Floor->Bounds.GetBox();
	const FVector Start(XY.X, XY.Y, Bounds.Max.Z + 25.0);
	const FVector End(XY.X, XY.Y, Bounds.Min.Z - 25.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHGroundDecoration), true);
	return Floor->LineTraceComponent(Hit, Start, End, Params) && Hit.ImpactNormal.Z >= (Preset ? Preset->MinimumUpNormal : GetDefault<UWHRoomGroundDecorationPreset>()->MinimumUpNormal);
}

bool UWHRoomGroundDecorationComponent::IsClear(const FVector& Point, float Clearance) const
{
	const AActor* Owner = GetOwner();
	if (!Owner) return false;
	TArray<UDungeonPortalPointComponent*> Portals;
	Owner->GetComponents(Portals);
	for (const UDungeonPortalPointComponent* Portal : Portals)
	{
		if (Portal && FVector::Dist2D(Point, Portal->GetComponentLocation()) < Clearance && FMath::Abs(Point.Z - Portal->GetComponentLocation().Z) < 250.0) return false;
	}
	TArray<UPrimitiveComponent*> Primitives;
	Owner->GetComponents(Primitives);
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive && Primitive->ComponentHasTag(ExclusionTag) && Primitive->Bounds.GetBox().ExpandBy(Clearance * 0.25).IsInsideOrOn(Point)) return false;
	}
	return true;
}

void UWHRoomGroundDecorationComponent::GenerateDecoration(int32 Seed)
{
	AActor* Owner = GetOwner();
	ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(Owner);
	if (!Room || !Room->MeshAnchor) return;
	ClearDecoration();
	const UWHRoomGroundDecorationPreset* Settings = Preset ? Preset.Get() : GetDefault<UWHRoomGroundDecorationPreset>();
	UMaterialInterface* DirtMaterial = Settings->DirtDecal.LoadSynchronous();

	TArray<UStaticMeshComponent*> FloorMeshes;
	TArray<double> CumulativeAreas;
	double TotalArea = 0.0;
	TArray<UStaticMeshComponent*> Meshes;
	Owner->GetComponents(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh || !Mesh->ComponentHasTag(FloorTag) || Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		const FBox Bounds = Mesh->Bounds.GetBox();
		const double Area = Bounds.GetSize().X * Bounds.GetSize().Y;
		if (Area <= 1.0) continue;
		TotalArea += Area;
		FloorMeshes.Add(Mesh);
		CumulativeAreas.Add(TotalArea);
	}
	if (FloorMeshes.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Ground decoration: %s has no collidable floor mesh tagged DecorFloor"), *Owner->GetName());
		return;
	}

	struct FLoadedGrass { UStaticMesh* Mesh; float Weight; };
	TArray<FLoadedGrass> Grass;
	float TotalWeight = 0.0f;
	for (const FWHGroundGrassVariant& Variant : Settings->GrassVariants)
	{
		if (Variant.Weight <= 0.0f) continue;
		if (UStaticMesh* Mesh = Variant.Mesh.LoadSynchronous())
		{
			Grass.Add({Mesh, Variant.Weight});
			TotalWeight += Variant.Weight;
		}
	}
	TMap<UStaticMesh*, UHierarchicalInstancedStaticMeshComponent*> Instancers;
	FRandomStream Stream(Seed);
	for (int32 PatchIndex = 0; PatchIndex < Settings->PatchCount; ++PatchIndex)
	{
		UStaticMeshComponent* Floor = nullptr;
		FHitResult CenterHit;
		for (int32 Attempt = 0; Attempt < Settings->MaxAttemptsPerPatch; ++Attempt)
		{
			const double Choice = Stream.FRandRange(0.0f, static_cast<float>(TotalArea));
			int32 FloorIndex = 0;
			while (FloorIndex < CumulativeAreas.Num() - 1 && Choice > CumulativeAreas[FloorIndex]) ++FloorIndex;
			UStaticMeshComponent* Candidate = FloorMeshes[FloorIndex];
			const FBox Bounds = Candidate->Bounds.GetBox();
			const FVector2D XY(Stream.FRandRange(Bounds.Min.X, Bounds.Max.X), Stream.FRandRange(Bounds.Min.Y, Bounds.Max.Y));
			if (TraceFloor(Candidate, XY, CenterHit) && IsClear(CenterHit.ImpactPoint, Settings->PortalClearance))
			{
				Floor = Candidate;
				break;
			}
		}
		if (!Floor) continue;
		const float Radius = Stream.FRandRange(FMath::Min(Settings->PatchRadius.X, Settings->PatchRadius.Y), FMath::Max(Settings->PatchRadius.X, Settings->PatchRadius.Y));
		const FVector Center = CenterHit.ImpactPoint;
		if (DirtMaterial)
		{
			UDecalComponent* Decal = NewObject<UDecalComponent>(Owner);
			Decal->ComponentTags.Add(GroundDecorationGeneratedTag);
			Decal->SetDecalMaterial(DirtMaterial);
			Decal->DecalSize = FVector(Settings->DecalProjectionDepth, Radius, Radius);
			Decal->SetupAttachment(Room->MeshAnchor);
			Owner->AddInstanceComponent(Decal);
			Decal->RegisterComponent();
			const FQuat Rotation = FRotationMatrix::MakeFromX(-CenterHit.ImpactNormal).ToQuat()
				* FQuat(FVector::ForwardVector, Stream.FRandRange(0.0f, 2.0f * PI));
			Decal->SetWorldLocationAndRotation(Center + CenterHit.ImpactNormal * 10.0, Rotation);
		}
		if (Grass.IsEmpty() || TotalWeight <= 0.0f) continue;
		for (int32 GrassIndex = 0; GrassIndex < Settings->GrassPerPatch; ++GrassIndex)
		{
			const float Distance = Radius * Settings->GrassInnerRadiusFraction * FMath::Sqrt(Stream.FRand());
			const float Angle = Stream.FRandRange(0.0f, 2.0f * PI);
			const FVector2D XY(Center.X + Distance * FMath::Cos(Angle), Center.Y + Distance * FMath::Sin(Angle));
			FHitResult GrassHit;
			if (!TraceFloor(Floor, XY, GrassHit) || !IsClear(GrassHit.ImpactPoint, Settings->PortalClearance * 0.5f)) continue;
			float Pick = Stream.FRandRange(0.0f, TotalWeight);
			UStaticMesh* ChosenMesh = Grass.Last().Mesh;
			for (const FLoadedGrass& Variant : Grass)
			{
				Pick -= Variant.Weight;
				if (Pick <= 0.0f) { ChosenMesh = Variant.Mesh; break; }
			}
			UHierarchicalInstancedStaticMeshComponent*& HISM = Instancers.FindOrAdd(ChosenMesh);
			if (!HISM)
			{
				HISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner);
				HISM->ComponentTags.Add(GroundDecorationGeneratedTag);
				HISM->SetStaticMesh(ChosenMesh);
				HISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				HISM->SetupAttachment(Room->MeshAnchor);
				Owner->AddInstanceComponent(HISM);
				HISM->RegisterComponent();
			}
			const float Scale = Stream.FRandRange(FMath::Min(Settings->GrassScale.X, Settings->GrassScale.Y), FMath::Max(Settings->GrassScale.X, Settings->GrassScale.Y));
			const FTransform WorldTransform(FRotator(0.0f, Stream.FRandRange(0.0f, 360.0f), 0.0f), GrassHit.ImpactPoint, FVector(Scale));
			HISM->AddInstance(WorldTransform.GetRelativeTransform(HISM->GetComponentTransform()));
		}
	}
}
