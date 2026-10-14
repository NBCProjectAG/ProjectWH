#include "WHItemEffectVisualActor.h"

#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"

#if WITH_DEV_AUTOMATION_TESTS
bool AWHItemEffectVisualActor::bShowCharacterAurasForTests = false;
#endif

bool AWHItemEffectVisualActor::AreCharacterAurasVisible()
{
#if WITH_DEV_AUTOMATION_TESTS
	return bShowCharacterAurasForTests;
#else
	return false;
#endif
}

AWHItemEffectVisualActor::AWHItemEffectVisualActor()
{
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(5.f);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	const auto Material = [](const TCHAR* Name)
	{
		return TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/WH/Item/VFX/Materials/%s.%s"), Name, Name)));
	};
	GroundMaterial = Material(TEXT("M_WHRelicDefenseGround"));
	ZombieMaterial = Material(TEXT("M_WHZombieAura"));
	SuppressionGroundMaterial = Material(TEXT("M_WHSuppressionGround"));
	SuppressionAuraMaterial = Material(TEXT("M_WHSuppressionAura"));
	PlagueGroundMaterial = Material(TEXT("M_WHPlagueGround"));
	PlagueAuraMaterial = Material(TEXT("M_WHPlagueAura"));
	PsychoMaterial = Material(TEXT("M_WHPsychoAura"));
	SealMaterial = Material(TEXT("M_WHSealAura"));
	GrimoireMaterial = Material(TEXT("M_WHGrimoireAura"));
}

void AWHItemEffectVisualActor::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
	RefreshVisuals();
}

void AWHItemEffectVisualActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHItemEffectVisualActor, VisualState);
}

void AWHItemEffectVisualActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelMaterialLoad();
	Super::EndPlay(EndPlayReason);
}

void AWHItemEffectVisualActor::Destroyed()
{
	// Initial replicated state can request assets before BeginPlay/EndPlay are available.
	CancelMaterialLoad();
	Super::Destroyed();
}

void AWHItemEffectVisualActor::CancelMaterialLoad()
{
	if (MaterialLoadHandle) MaterialLoadHandle->CancelHandle();
	MaterialLoadHandle.Reset();
	LoadingMaterialPaths.Reset();
}

void AWHItemEffectVisualActor::SetEffectState(APawn* Pawn, float DefenseRadius, bool bZombieAura, float SuppressionRadius)
{
	FWHItemVisualState State;
	State.TargetPawn = Pawn;
	State.DefenseRadius = DefenseRadius;
	State.bZombieAura = bZombieAura;
	State.SuppressionRadius = SuppressionRadius;
	SetVisualState(State);
}

void AWHItemEffectVisualActor::SetVisualState(const FWHItemVisualState& State)
{
	if (!HasAuthority()) return;
	FWHItemVisualState Next = State;
	Next.DefenseRadius = FMath::Max(0.f, Next.DefenseRadius);
	Next.SuppressionRadius = FMath::Max(0.f, Next.SuppressionRadius);
	Next.PlagueRadius = FMath::Max(0.f, Next.PlagueRadius);
	Next.GrimoireStacks = FMath::Clamp(Next.GrimoireStacks, 0, 5);
	const bool bPersistentStateChanged = !(VisualState.TargetPawn == Next.TargetPawn
		&& VisualState.DefenseRadius == Next.DefenseRadius && VisualState.bZombieAura == Next.bZombieAura
		&& VisualState.SuppressionRadius == Next.SuppressionRadius && VisualState.PlagueRadius == Next.PlagueRadius
		&& VisualState.bPsychoAura == Next.bPsychoAura && VisualState.bSealAura == Next.bSealAura
		&& VisualState.GrimoireStacks == Next.GrimoireStacks
		&& VisualState.SealActivatedAt == Next.SealActivatedAt);
	if (!bPersistentStateChanged && VisualState.PsychoHitAt == Next.PsychoHitAt) return;
	VisualState = Next;
	if (GetOwner() != Next.TargetPawn) SetOwner(Next.TargetPawn);
	// Start/stop/stack changes are urgent. Repeated hit accents use the normal 5 Hz schedule.
	if (bPersistentStateChanged) ForceNetUpdate();
	RefreshVisuals();
}

void AWHItemEffectVisualActor::OnRep_VisualState() { RefreshVisuals(); }

void AWHItemEffectVisualActor::RefreshVisuals()
{
	if (GetNetMode() == NM_DedicatedServer || IsActorBeingDestroyed()) return;
	float HalfHeight = 90.f;
	if (IsValid(VisualState.TargetPawn))
		if (const auto* Capsule = VisualState.TargetPawn->FindComponentByClass<UCapsuleComponent>())
			HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	TArray<FSoftObjectPath> MissingMaterials;
	const auto ResolveMaterial = [this, &MissingMaterials](const TSoftObjectPtr<UMaterialInterface>& Asset)
	{
		// Wait for completion rather than using an object that is still being streamed.
		if (MaterialLoadHandle && LoadingMaterialPaths.Contains(Asset.ToSoftObjectPath()))
			return static_cast<UMaterialInterface*>(nullptr);
		UMaterialInterface* Material = Asset.Get();
		if (!Material && !Asset.IsNull() && !FailedMaterialLoads.Contains(Asset.ToSoftObjectPath()))
			MissingMaterials.AddUnique(Asset.ToSoftObjectPath());
		return Material;
	};
	// Allocate only active layers. Already loaded materials can be displayed immediately.
	const auto Decal = [this, &ResolveMaterial](TObjectPtr<UDecalComponent>& Component, TSoftObjectPtr<UMaterialInterface>& Asset,
		const TCHAR* Name, float Radius, int32 SortOrder)
	{
		if (!Component && Radius > 0.f)
			if (UMaterialInterface* Material = ResolveMaterial(Asset))
			{
				Component = NewObject<UDecalComponent>(this, Name);
				Component->SetupAttachment(RootComponent);
				Component->SetDecalMaterial(Material);
				Component->SetFadeScreenSize(0.002f);
				Component->SetSortOrder(SortOrder);
				Component->DecalSize = FVector(28.f, Radius, Radius);
				Component->RegisterComponent();
			}
		if (Component && Radius > 0.f && Component->DecalSize != FVector(28.f, Radius, Radius))
		{
			Component->DecalSize = FVector(28.f, Radius, Radius);
			Component->MarkRenderStateDirty();
		}
	};
	const auto Billboard = [this, HalfHeight, &ResolveMaterial](TObjectPtr<UMaterialBillboardComponent>& Component,
		TSoftObjectPtr<UMaterialInterface>& Asset, const TCHAR* Name, bool bActive, float Width, float Height,
		TObjectPtr<UMaterialInstanceDynamic>* Dynamic = nullptr)
	{
		if (!Component && bActive)
			if (UMaterialInterface* Material = ResolveMaterial(Asset))
			{
				Component = NewObject<UMaterialBillboardComponent>(this, Name);
				Component->SetupAttachment(RootComponent);
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Component->SetCastShadow(false);
				if (Dynamic) *Dynamic = UMaterialInstanceDynamic::Create(Material, this);
				Component->AddElement(Dynamic ? Dynamic->Get() : Material, nullptr, false,
					HalfHeight * Width, HalfHeight * Height, nullptr);
				Component->RegisterComponent();
			}
		if (Component && bActive && Component->Elements.Num() == 1)
		{
			const auto& Element = Component->Elements[0];
			if (Element.BaseSizeX != HalfHeight * Width || Element.BaseSizeY != HalfHeight * Height)
			{
				auto Resized = Element;
				Resized.BaseSizeX = HalfHeight * Width;
				Resized.BaseSizeY = HalfHeight * Height;
				Component->SetElements({Resized});
			}
		}
	};
	Decal(GroundDecal, GroundMaterial, TEXT("DefenseGround"), VisualState.DefenseRadius, 0);
	Decal(SuppressionDecal, SuppressionGroundMaterial, TEXT("SuppressionGround"), VisualState.SuppressionRadius, 1);
	Decal(PlagueDecal, PlagueGroundMaterial, TEXT("PlagueGround"), VisualState.PlagueRadius, 2);
	if (AreCharacterAurasVisible())
	{
		Billboard(ZombieBillboard, ZombieMaterial, TEXT("ZombieAura"), VisualState.bZombieAura, 1.25f, 1.55f);
		Billboard(SuppressionBillboard, SuppressionAuraMaterial, TEXT("SuppressionAura"), VisualState.SuppressionRadius > 0.f, 1.12f, 1.35f);
		Billboard(PlagueBillboard, PlagueAuraMaterial, TEXT("PlagueAura"), VisualState.PlagueRadius > 0.f, 1.2f, 1.55f);
		Billboard(PsychoBillboard, PsychoMaterial, TEXT("PsychoAura"), VisualState.bPsychoAura, 1.05f, 1.25f, &PsychoMID);
		Billboard(SealBillboard, SealMaterial, TEXT("SealAura"), VisualState.bSealAura, 1.18f, 1.45f, &SealMID);
		Billboard(GrimoireBillboard, GrimoireMaterial, TEXT("GrimoireAura"), VisualState.GrimoireStacks > 0, 1.35f, 1.65f, &GrimoireMID);
	}
	if (GrimoireMID && LastGrimoireStacks != VisualState.GrimoireStacks)
	{
		LastGrimoireStacks = VisualState.GrimoireStacks;
		GrimoireMID->SetScalarParameterValue(TEXT("Stacks"), LastGrimoireStacks);
	}
	UpdatePlacement();
	if (!MissingMaterials.IsEmpty() && !MaterialLoadHandle)
	{
		LoadingMaterialPaths = MoveTemp(MissingMaterials);
		MaterialLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(LoadingMaterialPaths,
			FStreamableDelegate::CreateUObject(this, &AWHItemEffectVisualActor::OnMaterialsLoaded));
		if (!MaterialLoadHandle) OnMaterialsLoaded();
	}
}

void AWHItemEffectVisualActor::OnMaterialsLoaded()
{
	// Keep loaded assets alive until components have taken strong references to them.
	const TSharedPtr<FStreamableHandle> CompletedLoad = MoveTemp(MaterialLoadHandle);
	for (const FSoftObjectPath& Path : LoadingMaterialPaths)
		if (!Cast<UMaterialInterface>(Path.ResolveObject()))
		{
			FailedMaterialLoads.Add(Path);
			UE_LOG(LogTemp, Warning, TEXT("[WHItemVisual] Could not load material %s"), *Path.ToString());
		}
	LoadingMaterialPaths.Reset();
	// Use the latest state: an expired effect must not reappear after a slow load.
	RefreshVisuals();
}

void AWHItemEffectVisualActor::UpdatePlacement()
{
	APawn* Pawn = VisualState.TargetPawn;
	const bool bValidPawn = IsValid(Pawn) && !Pawn->IsActorBeingDestroyed();
	const bool bShowCharacterAuras = bValidPawn && AreCharacterAurasVisible();
	if (ZombieBillboard) ZombieBillboard->SetVisibility(bShowCharacterAuras && VisualState.bZombieAura);
	if (SuppressionBillboard) SuppressionBillboard->SetVisibility(bShowCharacterAuras && VisualState.SuppressionRadius > 0.f);
	if (PlagueBillboard) PlagueBillboard->SetVisibility(bShowCharacterAuras && VisualState.PlagueRadius > 0.f);
	if (PsychoBillboard) PsychoBillboard->SetVisibility(bShowCharacterAuras && VisualState.bPsychoAura);
	if (SealBillboard) SealBillboard->SetVisibility(bShowCharacterAuras && VisualState.bSealAura);
	if (GrimoireBillboard) GrimoireBillboard->SetVisibility(bShowCharacterAuras && VisualState.GrimoireStacks > 0);
	const auto HideGround = [this]()
	{
		if (GroundDecal) GroundDecal->SetVisibility(false);
		if (SuppressionDecal) SuppressionDecal->SetVisibility(false);
		if (PlagueDecal) PlagueDecal->SetVisibility(false);
		bHasGroundTrace = false;
	};
	if (!bValidPawn) { HideGround(); return; }
	SetActorLocation(Pawn->GetActorLocation());
	// Server timestamps age transient accents correctly for late relevance and joining clients.
	const auto* GameState = GetWorld()->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const auto Pulse = [Now](double At, double Duration)
	{
		return static_cast<float>(FMath::Clamp(1. - FMath::Max(0., Now - At) / Duration, 0., 1.));
	};
	const auto UpdatePulse = [](UMaterialInstanceDynamic* Material, float Value, float& Previous)
	{
		if (Material && Value != Previous)
		{
			Previous = Value;
			Material->SetScalarParameterValue(TEXT("Pulse"), Value);
		}
	};
	UpdatePulse(PsychoMID, VisualState.bPsychoAura ? Pulse(VisualState.PsychoHitAt, 0.65) : 0.f, LastPsychoPulse);
	UpdatePulse(SealMID, VisualState.bSealAura ? Pulse(VisualState.SealActivatedAt, 0.8) : 0.f, LastSealPulse);
	if (VisualState.DefenseRadius <= 0.f && VisualState.SuppressionRadius <= 0.f && VisualState.PlagueRadius <= 0.f)
	{
		HideGround();
		return;
	}
	float HalfHeight = 90.f;
	if (const auto* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>())
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Foot = Pawn->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	const double LocalNow = GetWorld()->GetTimeSeconds();
	// Moving pawns track the floor each frame. Stationary pawns still detect changing floors at 10 Hz.
	if (!bHasGroundTrace || GroundTracePawn.Get() != Pawn || !Foot.Equals(LastTraceFoot, 0.1f)
		|| LocalNow >= NextGroundTraceAt)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WHItemGround), false, Pawn);
		Params.AddIgnoredActor(this);
		CachedGroundHit = FHitResult();
		bGroundVisible = GetWorld()->LineTraceSingleByChannel(CachedGroundHit, Foot + FVector(0.f, 0.f, 20.f),
			Foot - FVector(0.f, 0.f, 50.f), ECC_Visibility, Params) && CachedGroundHit.ImpactNormal.Z > 0.45f;
		LastTraceFoot = Foot;
		GroundTracePawn = Pawn;
		NextGroundTraceAt = LocalNow + 0.1;
		bHasGroundTrace = true;
#if WITH_DEV_AUTOMATION_TESTS
		++GroundTraceCount;
#endif
	}
	const auto PlaceDecal = [this](UDecalComponent* Component, float Radius)
	{
		if (!Component) return;
		const bool bShow = bGroundVisible && Radius > 0.f;
		if (bShow)
			Component->SetWorldLocationAndRotation(CachedGroundHit.ImpactPoint + CachedGroundHit.ImpactNormal * 2.f,
				(-CachedGroundHit.ImpactNormal).Rotation());
		// Apply the final visibility once; do not dirty render state by toggling off then on.
		Component->SetVisibility(bShow);
	};
	PlaceDecal(GroundDecal, VisualState.DefenseRadius);
	PlaceDecal(SuppressionDecal, VisualState.SuppressionRadius);
	PlaceDecal(PlagueDecal, VisualState.PlagueRadius);
}

void AWHItemEffectVisualActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdatePlacement();
}
