#include "WHCandleActor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

AWHCandleActor::AWHCandleActor()
{
	PrimaryActorTick.bCanEverTick = false;

	CandleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CandleMesh"));
	RootComponent = CandleMesh;

	CandleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CandleLight"));
	CandleLight->SetupAttachment(CandleMesh);
	CandleLight->SetIntensity(1200.0f);
	CandleLight->SetAttenuationRadius(350.0f);
	CandleLight->SetLightColor(FLinearColor(1.0f, 0.55f, 0.25f));
	CandleLight->SetCastShadows(false);
}

void AWHCandleActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	UStaticMesh* SelectedMesh = bLit ? LitMesh : UnlitMesh;
	CandleMesh->SetStaticMesh(SelectedMesh);
	CandleLight->SetVisibility(bLit);
	if (SelectedMesh)
	{
		const FBoxSphereBounds Bounds = SelectedMesh->GetBounds();
		CandleLight->SetRelativeLocation(Bounds.Origin + FVector(0.0, 0.0, Bounds.BoxExtent.Z));
	}

	if (CandleMaterial)
	{
		UMaterialInstanceDynamic* Material = CandleMesh->CreateDynamicMaterialInstance(0, CandleMaterial);
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("WaxColor"), WaxColor);
			Material->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveColor);
			Material->SetScalarParameterValue(TEXT("EmissiveIntensity"), bLit ? EmissiveIntensity : 0.0f);
		}
	}
}
