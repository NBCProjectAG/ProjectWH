#include "WHChestGlowComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ChestOpenBurstDuration = 1.35f;
	const FName ChestOpenBurstAgeParameter(TEXT("OpenAge"));
	const FLinearColor ChestGlowColor(1.f, 0.6f, 0.22f);
}

UWHChestGlowComponent::UWHChestGlowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IdleMaterial(TEXT(
		"/Game/WH/Interaction/TreasureChest/M_WHTreasureChest_IdleGlow.M_WHTreasureChest_IdleGlow"));
	IdleGlowMaterial = IdleMaterial.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BurstMaterial(TEXT(
		"/Game/WH/Interaction/TreasureChest/M_WHTreasureChest_OpenGlow.M_WHTreasureChest_OpenGlow"));
	OpenGlowMaterial = BurstMaterial.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GlowPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	OpenGlowPlane = GlowPlane.Object;
}

bool UWHChestGlowComponent::IsDedicatedServer() const
{
	return GetNetMode() == NM_DedicatedServer;
}

void UWHChestGlowComponent::SetIdleGlow(UStaticMeshComponent* Body, UStaticMeshComponent* Lid, bool bOn)
{
	if (IsDedicatedServer() || !Body)
	{
		return;
	}
	UMaterialInterface* Overlay = bOn ? IdleGlowMaterial.Get() : nullptr;
	Body->SetOverlayMaterial(Overlay);
	if (Lid) Lid->SetOverlayMaterial(Overlay);

	if (!bOn || IdleGlowLightIntensity <= 0.f || !Body->GetStaticMesh())
	{
		if (IdleGlowLight)
		{
			IdleGlowLight->DestroyComponent();
			IdleGlowLight = nullptr;
		}
		return;
	}
	if (!IdleGlowLight)
	{
		IdleGlowLight = NewObject<UPointLightComponent>(GetOwner());
		IdleGlowLight->SetupAttachment(Body);
		IdleGlowLight->SetMobility(EComponentMobility::Movable);
		IdleGlowLight->SetCastShadows(false);
		IdleGlowLight->SetLightColor(ChestGlowColor, false);
		IdleGlowLight->SetIntensityUnits(ELightUnits::Candelas);
		IdleGlowLight->SetIntensity(IdleGlowLightIntensity);
		IdleGlowLight->SetAttenuationRadius(IdleGlowLightRadius);
		IdleGlowLight->RegisterComponent();
	}
	// 메시가 나중에 바뀌어도 상자 윗면 바로 위에 오도록 매번 맞춘다
	const FBox Bounds = Body->GetStaticMesh()->GetBoundingBox();
	IdleGlowLight->SetRelativeLocation(FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z + 25.f));
}

void UWHChestGlowComponent::PlayOpenBurst(UStaticMeshComponent* Body)
{
	if (IsDedicatedServer() || OpenGlowInstance || !Body || !Body->GetStaticMesh() || !OpenGlowMaterial || !OpenGlowPlane)
	{
		return;
	}
	constexpr double PlaneSize = 100.0;
	const FBox Bounds = Body->GetStaticMesh()->GetBoundingBox();
	const FVector Size = Bounds.GetSize();
	const FVector Mouth(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
	const double Width = 1.1 * FMath::Max(Size.X, Size.Y);
	const double Height = 2.8 * Size.Z;
	OpenGlowInstance = UMaterialInstanceDynamic::Create(OpenGlowMaterial, this);
	OpenGlowAge = 0.f;

	// 각도를 달리한 카드 3장으로 카메라가 돌아도 빛줄기가 보이게 한다
	for (const float Yaw : {0.f, 60.f, 120.f})
	{
		UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(GetOwner());
		Card->SetMobility(EComponentMobility::Movable);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetGenerateOverlapEvents(false);
		Card->SetCanEverAffectNavigation(false);
		Card->SetCastShadow(false);
		Card->SetupAttachment(Body);
		Card->SetStaticMesh(OpenGlowPlane);
		Card->SetMaterial(0, OpenGlowInstance);
		Card->SetRelativeTransform(FTransform(FRotator(0.f, Yaw, -90.f),
			Mouth + FVector(0.f, 0.f, Height * 0.5 - 4.f), FVector(Width / PlaneSize, Height / PlaneSize, 1.0)));
		Card->RegisterComponent();
		OpenGlowCards.Add(Card);
	}

	OpenGlowLight = NewObject<UPointLightComponent>(GetOwner());
	OpenGlowLight->SetupAttachment(Body);
	OpenGlowLight->SetMobility(EComponentMobility::Movable);
	OpenGlowLight->SetRelativeLocation(Mouth + FVector(0.f, 0.f, 10.f));
	OpenGlowLight->SetLightColor(ChestGlowColor, false);
	OpenGlowLight->SetIntensityUnits(ELightUnits::Candelas);
	OpenGlowLight->SetIntensity(0.f);
	OpenGlowLight->SetAttenuationRadius(180.f);
	OpenGlowLight->RegisterComponent();
	SetComponentTickEnabled(true);
}

void UWHChestGlowComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!OpenGlowInstance)
	{
		SetComponentTickEnabled(false);
		return;
	}
	OpenGlowAge += DeltaTime;
	if (OpenGlowAge >= ChestOpenBurstDuration)
	{
		ClearOpenBurst();
		return;
	}
	OpenGlowInstance->SetScalarParameterValue(ChestOpenBurstAgeParameter, OpenGlowAge);
	const float Rise = FMath::SmoothStep(0.f, 0.16f, OpenGlowAge);
	const float Decay = 1.f - FMath::SmoothStep(0.19f, ChestOpenBurstDuration, OpenGlowAge);
	if (OpenGlowLight) OpenGlowLight->SetIntensity(65.f * Rise * Decay);
}

void UWHChestGlowComponent::ClearOpenBurst()
{
	for (UStaticMeshComponent* Card : OpenGlowCards)
	{
		if (Card) Card->DestroyComponent();
	}
	OpenGlowCards.Reset();
	if (OpenGlowLight) OpenGlowLight->DestroyComponent();
	OpenGlowLight = nullptr;
	OpenGlowInstance = nullptr;
	SetComponentTickEnabled(false);
}
