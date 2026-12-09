#include "WHTreasureChest.h"
#include "WHLootComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WHChestGlowComponent.h"

namespace
{
	constexpr float OpenGlowDuration = 1.35f;
	const FName OpenGlowAgeParameter(TEXT("OpenAge"));
}

AWHTreasureChest::AWHTreasureChest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> GlowPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	OpenGlowPlane = GlowPlane.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(TEXT(
		"/Game/WH/Interaction/TreasureChest/M_WHTreasureChest_OpenGlow.M_WHTreasureChest_OpenGlow"));
	OpenGlowMaterial = GlowMaterial.Object;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;
	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(Mesh);
	LidHinge->SetMobility(EComponentMobility::Movable);
	LidHinge->SetRelativeLocation(FVector(0.f, -30.f, 38.f));
	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidHinge);
	LidMesh->SetMobility(EComponentMobility::Movable);
	LidMesh->SetRelativeLocation(FVector(0.f, 30.f, -38.f));
	LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	GlowComponent = CreateDefaultSubobject<UWHChestGlowComponent>(TEXT("GlowComponent"));

	LootComponent = CreateDefaultSubobject<UWHLootComponent>(TEXT("LootComponent"));
	LootComponent->bLootableFromStart = true;
	LootComponent->AutoLootRadius = 0.0f;
	LootComponent->bUseRunSeed = true;
	LootComponent->InteractionText = NSLOCTEXT("WHChest", "Open", "열기");
}

void AWHTreasureChest::BeginPlay()
{
	Super::BeginPlay();
	ApplyIdleGlow();
}

void AWHTreasureChest::ApplyIdleGlow()
{
	// 열리기 전까지만 빛난다. BeginPlay 전 복제 콜백에서는 BeginPlay가 맞춘다.
	if (HasActorBegunPlay() && GlowComponent)
	{
		GlowComponent->SetIdleGlow(Mesh, LidMesh, !bOpened);
	}
}

void AWHTreasureChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	bool bLidMoving = false;
	if (LidMesh && LidMesh->GetStaticMesh())
	{
		CurrentLidAngle = FMath::FInterpConstantTo(CurrentLidAngle, LidOpenAngle, DeltaSeconds, LidOpenSpeed);
		LidHinge->SetRelativeRotation(FRotator(0.f, 0.f, CurrentLidAngle));
		bLidMoving = !FMath::IsNearlyEqual(CurrentLidAngle, LidOpenAngle);
	}
	if (OpenGlowInstance)
	{
		UpdateOpenGlow(DeltaSeconds);
	}
	if (!bLidMoving && !OpenGlowInstance)
	{
		SetActorTickEnabled(false);
	}
}

void AWHTreasureChest::PlayOpenGlow()
{
	// 모든 보물상자 BP(문 보상 상자 등 포함)에서 재생한다
	if (OpenGlowInstance || !OpenGlowMaterial || !OpenGlowPlane || !Mesh->GetStaticMesh())
	{
		return;
	}
	constexpr double PlaneSize = 100.0;
	const FBox Bounds = Mesh->GetStaticMesh()->GetBoundingBox();
	const FVector Size = Bounds.GetSize();
	const FVector Mouth(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
	const double Width = 1.1 * FMath::Max(Size.X, Size.Y);
	const double Height = 2.8 * Size.Z;
	OpenGlowInstance = UMaterialInstanceDynamic::Create(OpenGlowMaterial, this);
	OpenGlowAge = 0.f;

	// Angled cards give the rays depth and keep them visible as the camera circles the chest.
	for (const float Yaw : {0.f, 60.f, 120.f})
	{
		UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(this);
		Card->SetMobility(EComponentMobility::Movable);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetGenerateOverlapEvents(false);
		Card->SetCanEverAffectNavigation(false);
		Card->SetCastShadow(false);
		Card->SetupAttachment(Mesh);
		Card->SetStaticMesh(OpenGlowPlane);
		Card->SetMaterial(0, OpenGlowInstance);
		Card->SetRelativeTransform(FTransform(FRotator(0.f, Yaw, -90.f),
			Mouth + FVector(0.f, 0.f, Height * 0.5 - 4.f), FVector(Width / PlaneSize, Height / PlaneSize, 1.0)));
		Card->RegisterComponent();
		OpenGlowCards.Add(Card);
	}

	OpenGlowLight = NewObject<UPointLightComponent>(this);
	OpenGlowLight->SetupAttachment(Mesh);
	OpenGlowLight->SetMobility(EComponentMobility::Movable);
	OpenGlowLight->SetRelativeLocation(Mouth + FVector(0.f, 0.f, 10.f));
	OpenGlowLight->SetLightColor(FLinearColor(1.f, 0.59f, 0.23f), false);
	OpenGlowLight->SetIntensityUnits(ELightUnits::Candelas);
	OpenGlowLight->SetIntensity(0.f);
	OpenGlowLight->SetAttenuationRadius(180.f);
	OpenGlowLight->RegisterComponent();
	SetActorTickEnabled(true);
}

void AWHTreasureChest::UpdateOpenGlow(float DeltaSeconds)
{
	OpenGlowAge += DeltaSeconds;
	if (OpenGlowAge < OpenGlowDuration)
	{
		OpenGlowInstance->SetScalarParameterValue(OpenGlowAgeParameter, OpenGlowAge);
		const float Rise = FMath::SmoothStep(0.f, 0.16f, OpenGlowAge);
		const float Decay = 1.f - FMath::SmoothStep(0.19f, OpenGlowDuration, OpenGlowAge);
		OpenGlowLight->SetIntensity(65.f * Rise * Decay);
		return;
	}
	for (UStaticMeshComponent* Card : OpenGlowCards)
	{
		Card->DestroyComponent();
	}
	OpenGlowCards.Reset();
	OpenGlowLight->DestroyComponent();
	OpenGlowLight = nullptr;
	OpenGlowInstance = nullptr;
}

UStaticMesh* AWHTreasureChest::GetBaseMeshAsset() const
{
	return Mesh ? Mesh->GetStaticMesh() : nullptr;
}

UStaticMesh* AWHTreasureChest::GetLidMeshAsset() const
{
	return LidMesh ? LidMesh->GetStaticMesh() : nullptr;
}

void AWHTreasureChest::ConfigureHingedVisuals(UStaticMesh* BaseMeshAsset, UStaticMesh* LidMeshAsset)
{
	if (!HasAuthority()) return;
	ReplicatedBaseMesh = BaseMeshAsset;
	ReplicatedLidMesh = LidMeshAsset;
	OnRep_HingedVisuals();
	ForceNetUpdate();
}

void AWHTreasureChest::OnRep_HingedVisuals()
{
	if (Mesh && ReplicatedBaseMesh) Mesh->SetStaticMesh(ReplicatedBaseMesh);
	if (LidMesh) LidMesh->SetStaticMesh(ReplicatedLidMesh);
	if (bOpened && LidMesh && LidMesh->GetStaticMesh()) SetActorTickEnabled(true);
	ApplyIdleGlow();
}

void AWHTreasureChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, bEscortRewardLocked);
	DOREPLIFETIME(ThisClass, bOpened);
	DOREPLIFETIME(ThisClass, ReplicatedBaseMesh);
	DOREPLIFETIME(ThisClass, ReplicatedLidMesh);
}

void AWHTreasureChest::NotifyLootInteracted()
{
	if (!HasAuthority() || bOpened) return;
	bOpened = true;
	OnRep_Opened();
	ForceNetUpdate();
}

void AWHTreasureChest::OnRep_Opened()
{
	if (bOpened)
	{
		OnChestOpened();
		if (LidMesh && LidMesh->GetStaticMesh()) SetActorTickEnabled(true);
	}

	// 이미 열린 상자가 나중에 복제돼 올 때(BeginPlay 전)는 개봉 연출을 재생하지 않는다
	if (bOpened && HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer)
	{
		if (OpenSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, OpenSound, GetActorLocation(), 1.f, 1.f, 0.f, OpenSoundAttenuation);
		}
		PlayOpenGlow();
	}
	ApplyIdleGlow();
}

void AWHTreasureChest::SetEscortRewardLocked(bool bLocked)
{
	if (!HasAuthority() || !LootComponent || bEscortRewardLocked == bLocked) return;
	bEscortRewardLocked = bLocked;
	LootComponent->SetLootSuppressed(bLocked);
	if (!bLocked) LootComponent->BecomeLootable();
	OnRep_EscortRewardLocked();
	ForceNetUpdate();
}

bool AWHTreasureChest::ConfigureEscortLootProfile(const FDataTableRowHandle& Profile)
{
	if (!HasAuthority() || !LootComponent || !Profile.DataTable || Profile.RowName.IsNone()
		|| !Profile.DataTable->FindRow<FWHLootTableRowStruct>(Profile.RowName, TEXT("EscortReward"), false)) return false;
	LootComponent->LootProfile = Profile;
	return true;
}

void AWHTreasureChest::OnRep_EscortRewardLocked()
{
	if (Mesh) Mesh->SetCollisionEnabled(bEscortRewardLocked ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}
