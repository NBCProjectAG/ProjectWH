#include "WHGhostTrail.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

AWHGhostTrail::AWHGhostTrail()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);

	PoseMesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("PoseMesh"));
	PoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PoseMesh->SetCastShadow(false);
	RootComponent = PoseMesh;
}

void AWHGhostTrail::Init(const USkeletalMeshComponent* Source, UMaterialInterface* Material, float InLifetime, float InOpacity)
{
	Lifetime = FMath::Max(InLifetime, 0.01f);
	Opacity = InOpacity;
	SetActorTransform(Source->GetComponentTransform());
	PoseMesh->SetSkinnedAssetAndUpdate(Source->GetSkinnedAsset());
	PoseMesh->CopyPoseFromSkeletalComponent(const_cast<USkeletalMeshComponent*>(Source));

	if (Material)
	{
		MID = UMaterialInstanceDynamic::Create(Material, this);
		for (int32 Index = 0; Index < PoseMesh->GetNumMaterials(); ++Index)
		{
			PoseMesh->SetMaterial(Index, MID);
		}
	}
}

void AWHGhostTrail::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Age += DeltaSeconds;
	if (MID)
	{
		MID->SetScalarParameterValue(TEXT("Opacity"), Opacity * FMath::Clamp(1.f - Age / Lifetime, 0.f, 1.f));
	}
	if (Age >= Lifetime)
	{
		Destroy();
	}
}
