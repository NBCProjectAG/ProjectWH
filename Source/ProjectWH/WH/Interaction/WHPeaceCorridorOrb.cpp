#include "WHPeaceCorridorOrb.h"
#include "WH/Tutorial/WHTutorialGameMode.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

UWHPeaceCorridorOrbInteractableComponent::UWHPeaceCorridorOrbInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHPeaceCorridorOrb", "Heal", "구체에서 회복");
	WaterSurfaceComponentName = NAME_None;
	WaterDropPerUse = 0.f;
}

void UWHPeaceCorridorOrbInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHPeaceCorridorOrbInteractableComponent, bConsumed);
}

bool UWHPeaceCorridorOrbInteractableComponent::CanInteract(const APawn* Instigator) const
{
	return !bConsumed && Super::CanInteract(Instigator);
}

void UWHPeaceCorridorOrbInteractableComponent::Interact(APawn* Instigator)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanInteract(Instigator))
	{
		return;
	}

	Super::Interact(Instigator);
	// The well records a successful use for this player, including at full health.
	if (!Super::CanInteract(Instigator))
	{
		bConsumed = true;
		if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
		{
			Tutorial->NotifyHealingOrbUsed(GetOwner());
		}
		HideOrb();
		GetOwner()->ForceNetUpdate();
	}
}

void UWHPeaceCorridorOrbInteractableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bConsumed)
	{
		HideOrb();
	}
}

void UWHPeaceCorridorOrbInteractableComponent::OnRep_Consumed()
{
	if (bConsumed)
	{
		HideOrb();
	}
}

void UWHPeaceCorridorOrbInteractableComponent::HideOrb() const
{
	if (AWHPeaceCorridorOrb* OwnerOrb = Cast<AWHPeaceCorridorOrb>(GetOwner()))
	{
		OwnerOrb->HideOrb();
	}
}

AWHPeaceCorridorOrb::AWHPeaceCorridorOrb()
{
	bReplicates = true;
	SetReplicateMovement(false);
	InteractionProbe = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionProbe"));
	SetRootComponent(InteractionProbe);
	InteractionProbe->InitSphereRadius(150.f);
	InteractionProbe->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionProbe->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionProbe->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionProbe->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	InteractionProbe->SetGenerateOverlapEvents(false);
	Fire = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fire"));
	Fire->SetupAttachment(InteractionProbe);
	Fire->SetRelativeScale3D(FVector(0.6025f, 0.6125f, 0.1425f));
	Orb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));
	Orb->SetupAttachment(Fire);
	Orb->SetRelativeLocation(FVector(0.f, 16.326531f, 1894.736884f));
	Orb->SetRelativeScale3D(FVector(1.659751f, 1.632653f, 7.017544f));
	PointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PointLight"));
	PointLight->SetupAttachment(Fire);
	PointLight->SetRelativeLocation(FVector(0.f, 16.326531f, 2175.438645f));
	PointLight->SetIntensity(13831.520508f);
	PointLight->SetLightColor(FLinearColor::FromSRGBColor(FColor(255, 118, 0)));
	PointLight->SetAttenuationRadius(137.807678f);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FireMesh(TEXT("/Game/FantasyBundle/Meshes/SM_Pillar01.SM_Pillar01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Game/Cosmic_VFX_SoftTofu/Resource/mesh/SM_Sphere.SM_Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> OrbMaterial(TEXT("/Game/AdvancedMagicFX13/Materials/MI_ky_vortex03_fire.MI_ky_vortex03_fire"));
	if (FireMesh.Succeeded()) Fire->SetStaticMesh(FireMesh.Object);
	if (SphereMesh.Succeeded()) Orb->SetStaticMesh(SphereMesh.Object);
	if (OrbMaterial.Succeeded()) Orb->SetMaterial(0, OrbMaterial.Object);
	Interactable = CreateDefaultSubobject<UWHPeaceCorridorOrbInteractableComponent>(TEXT("Interactable"));
}

void AWHPeaceCorridorOrb::HideOrb()
{
	Orb->SetVisibility(false, true);
	Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointLight->SetVisibility(false);
}
