#include "WHCartActor.h"

#include "WHCartEscortComponent.h"
#include "WHCartHealthWidget.h"
#include "WH/Interaction/WHTreasureChest.h"
#include "WH/Monster/Defense/WHDefenseTargetComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ChestShieldReleaseDuration = 1.f;
	const FName ChestShieldReleaseProgress(TEXT("ReleaseProgress"));
}

AWHCartActor::AWHCartActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	CartMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CartMesh"));
	SetRootComponent(CartMesh);
	CartMesh->SetMobility(EComponentMobility::Movable);
	CartMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	// Both players and monsters must be physically blocked by the cart.
	CartMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CartMesh->SetGenerateOverlapEvents(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Wagon(TEXT("/Game/FantasyBundle/Meshes/SM_Wagon01.SM_Wagon01"));
	if (Wagon.Succeeded()) CartMesh->SetStaticMesh(Wagon.Object);
	DestroyedCartVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DestroyedCartVisual"));
	DestroyedCartVisual->SetupAttachment(CartMesh);
	DestroyedCartVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DestroyedCartVisual->SetCastShadow(true);
	DestroyedCartVisual->SetVisibility(false);
	RewardChestAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RewardChestAnchor"));
	RewardChestAnchor->SetupAttachment(CartMesh);
	RewardChestAnchor->SetRelativeLocation(FVector(0.f, -90.f, 124.f));
	LockedChestShield = CreateDefaultSubobject<UNiagaraComponent>(TEXT("LockedChestShield"));
	LockedChestShield->SetupAttachment(RewardChestAnchor);
	LockedChestShield->SetAutoActivate(false);
	LockedChestShield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ShieldSystem(TEXT("/Game/RPGEnvironmentVFX/VFX/Niagara/N_Shield.N_Shield"));
	if (ShieldSystem.Succeeded()) LockedChestShield->SetAsset(ShieldSystem.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShieldSphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ChestShieldReleaseSphere = ShieldSphere.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShieldRelease(TEXT(
		"/Game/WH/VFX/Materials/M_WHCartShieldRelease.M_WHCartShieldRelease"));
	ChestShieldReleaseMaterial = ShieldRelease.Object;
	Escort = CreateDefaultSubobject<UWHCartEscortComponent>(TEXT("Escort"));
	DefenseTarget = CreateDefaultSubobject<UWHDefenseTargetComponent>(TEXT("DefenseTarget"));
	DefenseTarget->bTargetEnabled = false;
	HealthWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthWidget"));
	HealthWidget->SetupAttachment(CartMesh);
	HealthWidget->SetRelativeLocation(FVector(0.f, 0.f, 220.f));
	HealthWidget->SetWidgetSpace(EWidgetSpace::Screen);
	HealthWidget->SetWidgetClass(UWHCartHealthWidget::StaticClass());
	HealthWidget->SetDrawAtDesiredSize(true);
	HealthWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PushMagicEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("PushMagicEffect"));
	PushMagicEffect->SetupAttachment(CartMesh);
	PushMagicEffect->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
	PushMagicEffect->SetAutoActivate(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EnchantOverlay(TEXT("/Game/WH/VFX/Materials/MI_WHCartEnchantOverlay.MI_WHCartEnchantOverlay"));
	if (EnchantOverlay.Succeeded()) PushEnchantOverlayMaterial = EnchantOverlay.Object;
}

void AWHCartActor::BeginPlay()
{
	Super::BeginPlay();
	HealthWidget->InitWidget();
	RefreshHealthBar();
	RefreshLockedChestShield();
	// A Blueprint may have serialized an older collision profile. Apply the Pawn rule at runtime as well.
	CartMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh == CartMesh || Mesh == DestroyedCartVisual || !IsValid(Mesh)) continue;
		const UStaticMesh* Asset = Mesh->GetStaticMesh();
		if (Mesh->ComponentTags.Contains(TEXT("CartWheel"))
			|| (Asset && Asset->GetName().Contains(TEXT("WagonWheel"))))
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			WheelMeshes.Add(Mesh);
		}
	}
	RefreshPushMagicEffect();
	RefreshDestroyedVisual();
}

void AWHCartActor::RefreshHealthBar()
{
	if (!HealthWidget || !Escort) return;
	HealthWidget->SetVisibility(Escort->State == EWHCartEscortState::Escorting);
	if (UWHCartHealthWidget* Widget = Cast<UWHCartHealthWidget>(HealthWidget->GetUserWidgetObject()))
		Widget->SetHealth(Escort->CurrentHealth, Escort->MaxHealth);
}

void AWHCartActor::RefreshPushMagicEffect()
{
	if (!Escort) return;
	const bool bPushing = Escort->State == EWHCartEscortState::Escorting && Escort->bIsBeingPushed;
	if (PushMagicEffect)
	{
		if (bPushing) PushMagicEffect->Activate();
		else PushMagicEffect->Deactivate();
	}
	UMaterialInterface* Overlay = bPushing ? PushEnchantOverlayMaterial.Get() : nullptr;
	if (CartMesh) CartMesh->SetOverlayMaterial(Overlay);
	for (const TWeakObjectPtr<UStaticMeshComponent>& Wheel : WheelMeshes)
		if (Wheel.IsValid()) Wheel->SetOverlayMaterial(Overlay);
}

void AWHCartActor::RefreshLockedChestShield()
{
	if (!LockedChestShield || !Escort) return;
	const bool bChestLocked = Escort->bShowLockedChestOnCart && Escort->RewardChestClass
		&& (Escort->State == EWHCartEscortState::Waiting || Escort->State == EWHCartEscortState::Escorting);
	if (bChestLocked)
	{
		if (!LockedChestShield->IsActive()) LockedChestShield->Activate();
	}
	else
	{
		LockedChestShield->DeactivateImmediate();
		if (Escort->State == EWHCartEscortState::Arrived && Escort->bShowLockedChestOnCart && Escort->RewardChestClass
			&& HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer)
		{
			PlayChestShieldRelease();
		}
	}
}

void AWHCartActor::PlayChestShieldRelease()
{
	if (bChestShieldReleasePlayed || !ChestShieldReleaseSphere || !ChestShieldReleaseMaterial)
	{
		return;
	}
	bChestShieldReleasePlayed = true;
	ChestShieldReleaseAge = 0.f;
	ChestShieldReleaseMaterialInstance = UMaterialInstanceDynamic::Create(ChestShieldReleaseMaterial, this);
	ChestShieldReleaseMesh = NewObject<UStaticMeshComponent>(this, TEXT("ChestShieldRelease"));
	ChestShieldReleaseMesh->SetMobility(EComponentMobility::Movable);
	ChestShieldReleaseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestShieldReleaseMesh->SetGenerateOverlapEvents(false);
	ChestShieldReleaseMesh->SetCanEverAffectNavigation(false);
	ChestShieldReleaseMesh->SetCastShadow(false);
	ChestShieldReleaseMesh->SetupAttachment(RewardChestAnchor);
	ChestShieldReleaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 37.f));
	ChestShieldReleaseMesh->SetRelativeScale3D(FVector(1.62f, 1.48f, 1.52f));
	ChestShieldReleaseMesh->SetStaticMesh(ChestShieldReleaseSphere);
	ChestShieldReleaseMesh->SetMaterial(0, ChestShieldReleaseMaterialInstance);
	ChestShieldReleaseMesh->RegisterComponent();
}

void AWHCartActor::UpdateChestShieldRelease(float DeltaSeconds)
{
	if (!ChestShieldReleaseMesh)
	{
		return;
	}
	ChestShieldReleaseAge += DeltaSeconds;
	if (ChestShieldReleaseAge >= ChestShieldReleaseDuration)
	{
		ChestShieldReleaseMesh->DestroyComponent();
		ChestShieldReleaseMesh = nullptr;
		ChestShieldReleaseMaterialInstance = nullptr;
		return;
	}
	ChestShieldReleaseMaterialInstance->SetScalarParameterValue(
		ChestShieldReleaseProgress, ChestShieldReleaseAge / ChestShieldReleaseDuration);
}

void AWHCartActor::RefreshDestroyedVisual()
{
	if (!Escort || !CartMesh || !DestroyedCartVisual) return;
	const bool bShowWreck = Escort->State == EWHCartEscortState::Destroyed
		&& DestroyedCartVisual->GetStaticMesh() != nullptr;
	CartMesh->SetVisibility(!bShowWreck, false);
	DestroyedCartVisual->SetVisibility(bShowWreck, false);
	for (const TWeakObjectPtr<UStaticMeshComponent>& Wheel : WheelMeshes)
		if (Wheel.IsValid()) Wheel->SetVisibility(!bShowWreck || !bHideIntactWheelsWhenDestroyed, false);
}

void AWHCartActor::RefreshClimbBlockers()
{
	// Only a successful arrival frees the cart; a destroyed cart stays unclimbable.
	if (!Escort || Escort->State != EWHCartEscortState::Arrived) return;
	// Runs on the server and on every client through OnRep_State, so predicted character movement agrees.
	TInlineComponentArray<UBoxComponent*> Boxes(this);
	for (UBoxComponent* Box : Boxes)
		if (IsValid(Box)) Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWHCartActor::PostNetReceiveLocationAndRotation()
{
	// While escorting, clients place the cart from the replicated route distance; skip the stepped snap.
	if (Escort && Escort->IsClientRouteSmoothingActive()) return;
	Super::PostNetReceiveLocationAndRotation();
}

void AWHCartActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateChestShieldRelease(DeltaSeconds);
	// Replicated actor locations arrive in steps. Use the active route speed for continuous wheel motion.
	if (WheelMeshes.IsEmpty() || !Escort || !Escort->bIsBeingPushed
		|| Escort->State != EWHCartEscortState::Escorting || DeltaSeconds <= 0.f
		|| WheelRadiusCm <= KINDA_SMALL_NUMBER || WheelLocalAxis.IsNearlyZero()) return;
	const float TravelCm = FMath::Max(0.f, Escort->MoveSpeed) * DeltaSeconds;
	const float AngleRadians = WheelRotationSign * TravelCm / WheelRadiusCm;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Wheel : WheelMeshes)
		if (Wheel.IsValid())
		{
			const float Direction = Wheel->ComponentTags.Contains(TEXT("CartWheelReverse")) ? -1.f : 1.f;
			Wheel->AddLocalRotation(FQuat(WheelLocalAxis.GetSafeNormal(), AngleRadians * Direction));
		}
}
