#include "WHCartEscortComponent.h"

#include "WHCartActor.h"
#include "WH/Interaction/WHTreasureChest.h"
#include "WH/Interaction/WHInteractionComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Defense/WHDefenseTargetComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "WH/UI/ViewModels/WHToastViewModel.h"
#include "Components/SphereComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SceneComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/OverlapResult.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "MVVMGameSubsystem.h"
#include "Types/MVVMViewModelCollection.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

UWHCartEscortComponent::UWHCartEscortComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHCartEscort", "HoldToPush", "길게 눌러 수레 밀기");
	static ConstructorHelpers::FClassFinder<AWHTreasureChest> Chest(TEXT("/Game/WH/Interaction/BP_WHTreasureChest"));
	if (Chest.Succeeded()) RewardChestClass = Chest.Class;
	static ConstructorHelpers::FObjectFinder<UDataTable> LootTable(TEXT("/Game/WH/Item/Data/DataTable/DT_WHTreasureChest.DT_WHTreasureChest"));
	if (LootTable.Succeeded())
	{
		RewardLootProfile.DataTable = LootTable.Object;
		RewardLootProfile.RowName = TEXT("Test_TreasureChest");
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CircleMesh(TEXT("/Game/Fab/Free_Spells/Mesh/SM_Free_Spells_Plane.SM_Free_Spells_Plane"));
	if (CircleMesh.Succeeded()) DestinationCircleMesh = CircleMesh.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CircleMaterial(TEXT("/Game/Fab/Free_Spells/Materials/M_Free_Spells_Circle.M_Free_Spells_Circle"));
	if (CircleMaterial.Succeeded()) DestinationCircleMaterial = CircleMaterial.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ArrivalEffect(TEXT("/Game/Fab/Free_Spells/VFX_Niagara/NS_Free_Spells_LevelUp.NS_Free_Spells_LevelUp"));
	if (ArrivalEffect.Succeeded()) ArrivalEffectSystem = ArrivalEffect.Object;
}

void UWHCartEscortComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Cart = GetOwner();
	if (!Cart) return;
	RefreshRoomReference();
	if (Cart->HasAuthority() && bUseManualRoomClear && Room.IsValid() && !Room->ConfigureManualClearRule())
		UE_LOG(LogTemp, Warning, TEXT("[CartEscort] Could not set manual clear rule on %s"), *GetNameSafe(Room->GetOwner()));
	if (Cart->HasAuthority() && bDisableRoomStartSpawns && Room.IsValid())
	{
		TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(Room->GetOwner());
		for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
			if (IsValid(Spawner)) Spawner->bSpawnOnRoomStart = false;
	}
	BuildRouteFromWaypoints();
	if (Cart->HasAuthority())
		if (const USplineComponent* InitialRoute = ResolveRoute())
		{
			Cart->SetActorLocationAndRotation(
				Cart->GetActorLocation() + FVector(0.f, 0.f, CartHeightOffset),
				GetFacingRotationAtDistance(InitialRoute, DistanceAlongRoute), false);
		}
	CreateDestinationCircle();

	// The interaction scanner finds actor collision, not actor components.
	InteractionProbe = NewObject<USphereComponent>(Cart, TEXT("CartInteractionProbe"));
	InteractionProbe->InitSphereRadius(100.f);
	InteractionProbe->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionProbe->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionProbe->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionProbe->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	InteractionProbe->SetupAttachment(Cart->GetRootComponent());
	InteractionProbe->RegisterComponent();

	if (Cart->HasAuthority())
	{
		InitializeAutomaticWaves();
		Cart->SetReplicates(true);
		Cart->SetReplicateMovement(true);
		CurrentHealth = FMath::Max(1.f, MaxHealth);
		Cart->OnTakeAnyDamage.AddDynamic(this, &ThisClass::HandleAnyDamage);
		if (bShowLockedChestOnCart) SpawnLockedRewardChest();
	}
}

void UWHCartEscortComponent::RefreshRoomReference()
{
	if (Room.IsValid() || !GetOwner()) return;
	AActor* RoomActor = RoomActorOverride;
	if (!RoomActor) RoomActor = GetOwner()->GetParentActor();
	if (!RoomActor) RoomActor = GetOwner()->GetOwner();
	if (RoomActor) Room = RoomActor->FindComponentByClass<UWHRoomComponent>();
}

void UWHCartEscortComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(FailureCheckTimer);
	if (GetOwner()) GetOwner()->OnTakeAnyDamage.RemoveDynamic(this, &ThisClass::HandleAnyDamage);
	if (DestinationCircle.IsValid()) DestinationCircle->DestroyComponent();
	if (DestinationNiagara.IsValid()) DestinationNiagara->DestroyComponent();
	Super::EndPlay(Reason);
}

void UWHCartEscortComponent::CreateDestinationCircle()
{
	if ((!DestinationCircleMesh && !DestinationCircleNiagaraSystem) || !GetWorld()) return;
	const USplineComponent* Route = ResolveRoute();
	if (!Route || Route->GetNumberOfSplinePoints() < 2)
	{
		UE_LOG(LogTemp, Warning, TEXT("[CartEscort] Destination circle skipped: no valid route for %s"), *GetNameSafe(GetOwner()));
		return;
	}
	const float RouteLength = Route->GetSplineLength();
	const FVector Destination = Route->GetLocationAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World);
	const FVector OffsetWorld = Route->GetQuaternionAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World)
		.RotateVector(DestinationCircleOffset);
	FVector CircleLocation = Destination + OffsetWorld;
	// Waypoints may sit below the visible floor. Use the closest upward-facing world-static surface.
	TArray<FHitResult> GroundHits;
	FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(CartDestinationGround), false, GetOwner());
	GetWorld()->LineTraceMultiByObjectType(GroundHits,
		CircleLocation + FVector(0.f, 0.f, 500.f), CircleLocation - FVector(0.f, 0.f, 1000.f),
		FCollisionObjectQueryParams(ECC_WorldStatic), GroundQuery);
	const FHitResult* Ground = nullptr;
	for (const FHitResult& Hit : GroundHits)
		if (Hit.bBlockingHit && Hit.ImpactNormal.Z > 0.5f
			&& (!Ground || FMath::Abs(Hit.ImpactPoint.Z - CircleLocation.Z) < FMath::Abs(Ground->ImpactPoint.Z - CircleLocation.Z)))
			Ground = &Hit;
	if (Ground) CircleLocation.Z = Ground->ImpactPoint.Z;
	CircleLocation.Z += DestinationCircleHeightOffset;
	UE_LOG(LogTemp, Log, TEXT("[CartEscort] Destination circle %s: route=%s owner=%s raw=%s ground=%s final=%s mesh=%s niagara=%s"),
		*GetNameSafe(GetOwner()), *GetNameSafe(Route), *GetNameSafe(Route->GetOwner()), *Destination.ToCompactString(),
		Ground ? *Ground->ImpactPoint.ToCompactString() : TEXT("none"), *CircleLocation.ToCompactString(),
		*GetNameSafe(DestinationCircleMesh), *GetNameSafe(DestinationCircleNiagaraSystem));
	if (DestinationCircle.IsValid())
	{
		DestinationCircle->SetWorldLocation(CircleLocation);
	}
	else if (DestinationCircleMesh)
	{
		AActor* Cart = GetOwner();
		UStaticMeshComponent* Circle = NewObject<UStaticMeshComponent>(Cart, TEXT("EscortDestinationCircle"));
		Circle->SetMobility(EComponentMobility::Movable);
		Circle->SetStaticMesh(DestinationCircleMesh);
		if (DestinationCircleMaterial) Circle->SetMaterial(0, DestinationCircleMaterial);
		Circle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Circle->SetGenerateOverlapEvents(false);
		Circle->SetCastShadow(false);
		Cart->AddInstanceComponent(Circle);
		Circle->RegisterComponent();
		Circle->SetWorldLocation(CircleLocation);
		Circle->SetWorldScale3D(FVector(DestinationCircleScale, DestinationCircleScale, 1.f));
		DestinationCircle = Circle;
	}
	if (DestinationNiagara.IsValid())
	{
		DestinationNiagara->SetWorldLocation(CircleLocation);
	}
	else if (DestinationCircleNiagaraSystem)
	{
		AActor* Cart = GetOwner();
		UNiagaraComponent* Effect = NewObject<UNiagaraComponent>(Cart, TEXT("EscortDestinationNiagara"));
		Effect->SetAsset(DestinationCircleNiagaraSystem);
		Effect->SetAutoActivate(false);
		Effect->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cart->AddInstanceComponent(Effect);
		Effect->RegisterComponent();
		Effect->SetWorldLocation(CircleLocation);
		Effect->SetWorldScale3D(FVector(DestinationNiagaraScale));
		Effect->Activate();
		DestinationNiagara = Effect;
	}
	DestinationCircleRouteEnd = Destination;
	bHasDestinationCircleRouteEnd = true;
}

void UWHCartEscortComponent::PlayArrivalEffect()
{
	if (bArrivalEffectPlayed || !ArrivalEffectSystem || !GetWorld()) return;
	// The route can change after BeginPlay; refresh the marker before using its position.
	CreateDestinationCircle();
	FVector EffectLocation;
	if (DestinationCircle.IsValid()) EffectLocation = DestinationCircle->GetComponentLocation();
	else if (DestinationNiagara.IsValid()) EffectLocation = DestinationNiagara->GetComponentLocation();
	else
	{
		const USplineComponent* Route = ResolveRoute();
		if (!Route || Route->GetNumberOfSplinePoints() < 2) return;
		const float RouteLength = Route->GetSplineLength();
		EffectLocation = Route->GetLocationAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World)
			+ Route->GetQuaternionAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World).RotateVector(DestinationCircleOffset)
			+ FVector(0.f, 0.f, DestinationCircleHeightOffset);
	}
	EffectLocation.Z += ArrivalEffectHeightOffset;
	if (UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ArrivalEffectSystem, EffectLocation,
		FRotator::ZeroRotator, FVector(ArrivalEffectScale)))
	{
		bArrivalEffectPlayed = true;
		UE_LOG(LogTemp, Log, TEXT("[CartEscort] Arrival effect %s at %s for %s"),
			*GetNameSafe(ArrivalEffectSystem), *EffectLocation.ToCompactString(), *GetNameSafe(GetOwner()));
	}
}

void UWHCartEscortComponent::SpawnLockedRewardChest()
{
	AActor* Cart = GetOwner();
	if (!Cart || !Cart->HasAuthority() || !RewardChestClass || !GetWorld() || IsValid(CartRewardChest)) return;
	USceneComponent* Anchor = nullptr;
	if (const AWHCartActor* CartActor = Cast<AWHCartActor>(Cart)) Anchor = CartActor->RewardChestAnchor;
	if (!Anchor) Anchor = Cart->GetRootComponent();
	if (!Anchor) return;
	const FTransform SpawnTransform = Anchor->GetComponentTransform();
	AWHTreasureChest* Chest = GetWorld()->SpawnActorDeferred<AWHTreasureChest>(RewardChestClass, SpawnTransform, Cart, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Chest) return;
	Chest->SetEscortRewardLocked(true);
	UGameplayStatics::FinishSpawningActor(Chest, SpawnTransform);
	if (!Chest->ConfigureEscortLootProfile(RewardLootProfile))
	{
		UE_LOG(LogTemp, Error, TEXT("[CartEscort] Invalid reward loot profile %s on %s"), *RewardLootProfile.RowName.ToString(), *GetNameSafe(Cart));
		Chest->Destroy();
		return;
	}
	Chest->AttachToComponent(Anchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	CartRewardChest = Chest;
}

void UWHCartEscortComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, State);
	DOREPLIFETIME(ThisClass, bIsBeingPushed);
	DOREPLIFETIME(ThisClass, CurrentHealth);
	DOREPLIFETIME(ThisClass, DistanceAlongRoute);
	DOREPLIFETIME(ThisClass, bRoomActive);
}

bool UWHCartEscortComponent::CanInteract(const APawn* Instigator) const
{
	// Clients cannot read RoomState (not replicated), so they use the server's replicated copy.
	const bool bRoomReady = GetOwner() && GetOwner()->HasAuthority()
		? (!Room.IsValid() || Room->GetRoomState() == EWHRoomStateType::Active)
		: bRoomActive;
	return Instigator && Instigator->IsPlayerControlled()
		&& (State == EWHCartEscortState::Waiting || State == EWHCartEscortState::Escorting)
		&& bRoomReady
		&& !HasNearbyBlockingMonster();
}

bool UWHCartEscortComponent::HasNearbyBlockingMonster() const
{
	if (MonsterPushBlockRadius <= 0.f || !GetOwner() || !GetWorld()) return false;
	const FVector CartLocation = GetOwner()->GetActorLocation();
	const float QueryRadius = FMath::Sqrt(FMath::Square(MonsterPushBlockRadius) + FMath::Square(HeightTolerance));
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CartPushMonsterBlock), false, GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, CartLocation, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(QueryRadius), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Overlap.GetActor());
		if (IsValid(Monster) && !Monster->IsDead()
			&& FVector::Dist2D(CartLocation, Monster->GetActorLocation()) <= MonsterPushBlockRadius
			&& FMath::Abs(CartLocation.Z - Monster->GetActorLocation().Z) <= HeightTolerance)
			return true;
	}
	return false;
}

void UWHCartEscortComponent::Interact(APawn* Instigator)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanInteract(Instigator)) return;
	if (ActivePusher.IsValid() && ActivePusher.Get() != Instigator) return;
	if (State == EWHCartEscortState::Waiting)
	{
		BuildRouteFromWaypoints();
		CreateDestinationCircle();
		USplineComponent* ActiveRoute = ResolveRoute();
		if (!ActiveRoute || ActiveRoute->GetSplineLength() <= KINDA_SMALL_NUMBER)
		{
			UE_LOG(LogTemp, Error, TEXT("[CartEscort] %s needs a nonempty Route spline on its parent room or an explicit RouteActor"), *GetNameSafe(GetOwner()));
			return;
		}
		// A room ChildActorComponent attaches CartMesh to the room. Attached actors
		// replicate a relative attachment offset instead of their world movement.
		// The room is placed by now, so switch the moving cart to world movement.
		if (GetOwner()->GetRootComponent() && GetOwner()->GetRootComponent()->GetAttachParent())
		{
			GetOwner()->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			UE_LOG(LogTemp, Log, TEXT("[CartEscort] Detached moving cart %s at %s for world movement replication"),
				*GetNameSafe(GetOwner()), *GetOwner()->GetActorLocation().ToCompactString());
		}
		UE_LOG(LogTemp, Log, TEXT("[CartEscort] Started %s: route=%s owner=%s points=%d length=%.1f cart=%s start=%s"),
			*GetNameSafe(GetOwner()), *GetNameSafe(ActiveRoute), *GetNameSafe(ActiveRoute->GetOwner()),
			ActiveRoute->GetNumberOfSplinePoints(), ActiveRoute->GetSplineLength(),
			*GetOwner()->GetActorLocation().ToCompactString(),
			*ActiveRoute->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World).ToCompactString());
		State = EWHCartEscortState::Escorting;
		OnRep_State();
		if (!AmbientSpawnerComponentName.IsNone())
			if (UWHRoomMonsterSpawnerComponent* Spawner = FindSpawner(AmbientSpawnerComponentName)) Spawner->StartSpawning();
	}
	ActivePusher = Instigator;
	if (!bIsBeingPushed)
	{
		bIsBeingPushed = true;
		OnRep_Pushing();
	}
	GetOwner()->ForceNetUpdate();
}

void UWHCartEscortComponent::EndHoldInteract(APawn* Instigator)
{
	StopPush(Instigator);
}

void UWHCartEscortComponent::StopPush(APawn* Instigator)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !bIsBeingPushed
		|| (Instigator && ActivePusher.Get() != Instigator)) return;
	ActivePusher.Reset();
	bIsBeingPushed = false;
	OnRep_Pushing();
	GetOwner()->ForceNetUpdate();
}

void UWHCartEscortComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!GetOwner() || !GetWorld()) return;
	if ((DestinationCircleMesh || DestinationCircleNiagaraSystem)
		&& GetWorld()->GetTimeSeconds() >= NextDestinationCircleRetryTime)
	{
		NextDestinationCircleRetryTime = GetWorld()->GetTimeSeconds() + 1.f;
		const USplineComponent* Route = ResolveRoute();
		if (!Route || Route->GetNumberOfSplinePoints() < 2
			|| !bHasDestinationCircleRouteEnd
			|| (!DestinationCircle.IsValid() && !DestinationNiagara.IsValid())
			|| !Route->GetLocationAtDistanceAlongSpline(Route->GetSplineLength(), ESplineCoordinateSpace::World)
				.Equals(DestinationCircleRouteEnd, 1.f))
			CreateDestinationCircle();
	}
	if (DestinationNiagara.IsValid() && !DestinationNiagara->IsActive()) DestinationNiagara->Activate(true);
	if (GetOwner()->HasAuthority())
	{
		bRoomActive = !Room.IsValid() || Room->GetRoomState() == EWHRoomStateType::Active;
		if (State == EWHCartEscortState::Escorting) Advance(DeltaTime);
	}
	else TickClientSmoothing(DeltaTime);
}

bool UWHCartEscortComponent::IsClientRouteSmoothingActive() const
{
	return bClientRouteSmoothing && GetOwner() && !GetOwner()->HasAuthority();
}

void UWHCartEscortComponent::TickClientSmoothing(float DeltaTime)
{
	// ReplicatedMovement reaches clients at the server net rate and snaps without interpolation.
	// The route spline is rebuilt identically on clients, so place the cart from the replicated distance instead.
	if (bClientRouteFallback) return;
	const USplineComponent* Route = State != EWHCartEscortState::Waiting ? ResolveRoute() : nullptr;
	if (!Route)
	{
		bClientRouteSmoothing = false;
		return;
	}
	if (!bClientRouteSmoothing)
	{
		// A replicated child actor can begin play before its parent room link exists on clients.
		// The waypoints live on the room, so wait until it resolves.
		RefreshRoomReference();
		if (!Room.IsValid()) return;
		// The dungeon generator can move the room after BeginPlay. Rebuild the route like the server does at escort start.
		BuildRouteFromWaypoints();
		if (Route->GetSplineLength() <= KINDA_SMALL_NUMBER) return;
		const FVector Expected = Route->GetLocationAtDistanceAlongSpline(DistanceAlongRoute, ESplineCoordinateSpace::World);
		if (FVector::Dist2D(Expected, GetOwner()->GetActorLocation()) > ClientSnapDistance)
		{
			// The local route does not match the server cart. Keep the stepped but correct replicated movement.
			bClientRouteFallback = true;
			UE_LOG(LogTemp, Warning, TEXT("[CartEscort] Client route mismatch on %s: route=%s cart=%s dist=%.1f len=%.1f attachParent=%s. Using replicated movement."),
				*GetNameSafe(GetOwner()), *Expected.ToCompactString(), *GetOwner()->GetActorLocation().ToCompactString(),
				DistanceAlongRoute, Route->GetSplineLength(), *GetNameSafe(GetOwner()->GetAttachParentActor()));
			return;
		}
		ClientDistanceAlongRoute = DistanceAlongRoute;
		bClientRouteSmoothing = true;
	}
	const float RouteLength = Route->GetSplineLength();
	if (State == EWHCartEscortState::Escorting && bIsBeingPushed)
		ClientDistanceAlongRoute += FMath::Max(0.f, MoveSpeed) * DeltaTime;
	const float Error = DistanceAlongRoute - ClientDistanceAlongRoute;
	if (FMath::Abs(Error) > ClientSnapDistance) ClientDistanceAlongRoute = DistanceAlongRoute;
	else ClientDistanceAlongRoute += Error * FMath::Min(1.f, ClientCorrectionRate * DeltaTime);
	ClientDistanceAlongRoute = FMath::Clamp(ClientDistanceAlongRoute, 0.f, RouteLength);
	const FVector Location = Route->GetLocationAtDistanceAlongSpline(ClientDistanceAlongRoute, ESplineCoordinateSpace::World)
		+ FVector(0.f, 0.f, CartHeightOffset);
	GetOwner()->SetActorLocationAndRotation(Location, GetFacingRotationAtDistance(Route, ClientDistanceAlongRoute), false);
}

void UWHCartEscortComponent::Advance(float DeltaTime)
{
	const USplineComponent* Route = ResolveRoute();
	if (!Route || !GetOwner()) return;
	const FVector CartPosition = GetOwner()->GetActorLocation();
	if (Room.IsValid() && DamagePerMonsterPerSecond > 0.f)
	{
		int32 NearbyMonsters = 0;
		for (AActor* Monster : Room->GetLivingRoomMonsters())
			if (IsValid(Monster) && FVector::Dist2D(CartPosition, Monster->GetActorLocation()) <= MonsterDamageRadius
				&& FMath::Abs(Monster->GetActorLocation().Z - CartPosition.Z) <= HeightTolerance) ++NearbyMonsters;
		if (NearbyMonsters > 0) ApplyCartDamage(DamagePerMonsterPerSecond * NearbyMonsters * DeltaTime);
		if (State != EWHCartEscortState::Escorting) return;
	}
	for (int32 Index = 0; Index < WaveTriggers.Num(); ++Index)
	{
		const FWHCartWaveTrigger& Trigger = WaveTriggers[Index];
		if (!ActivatedWaves.Contains(Index) && IsValid(Trigger.Marker)
			&& FVector::Dist2D(CartPosition, Trigger.Marker->GetActorLocation()) <= Trigger.TriggerRadius)
			ActivateWave(Index);
	}
	for (int32 Index = 0; Index < AutomaticWavePoints.Num(); ++Index)
		if (!ActivatedAutomaticWaves.Contains(Index) && AutomaticWavePoints[Index].IsValid()
			&& FVector::Dist2D(CartPosition, AutomaticWavePoints[Index]->GetComponentLocation()) <= AutoWaveTriggerRadius)
			ActivateAutomaticWave(Index);

	if (!bIsBeingPushed) return;
	if (HasNearbyBlockingMonster())
	{
		StopPush(nullptr);
		return;
	}
	if (!ActivePusher.IsValid() || !ActivePusher->GetController())
	{
		StopPush(nullptr);
		return;
	}
	// 클라이언트가 종료 RPC를 보내지 못한 경우에도 서버에서 같은 거리 제한을 적용한다.
	const float PusherDistance = FMath::Max(0.f, FVector::Dist(ActivePusher->GetActorLocation(), CartPosition)
		- GetOwner()->GetSimpleCollisionRadius());
	if (PusherDistance > HoldReleaseDistance)
	{
		StopPush(nullptr);
		return;
	}

	const float RouteLength = Route->GetSplineLength();
	const float NextDistance = FMath::Min(DistanceAlongRoute + FMath::Max(0.f, MoveSpeed) * DeltaTime, RouteLength);
	const FVector NextLocation = Route->GetLocationAtDistanceAlongSpline(NextDistance, ESplineCoordinateSpace::World)
		+ FVector(0.f, 0.f, CartHeightOffset);
	const FRotator NextRotation = GetFacingRotationAtDistance(Route, NextDistance);
	// The room-authored spline defines the safe path. Sweeping the full wagon mesh
	// against the ground can reject every move when its pivot starts inside the floor.
	if (GetOwner()->SetActorLocationAndRotation(NextLocation, NextRotation, false))
	{
		DistanceAlongRoute = NextDistance;
		if (DistanceAlongRoute >= RouteLength - KINDA_SMALL_NUMBER) FinishSuccess();
	}
}

FRotator UWHCartEscortComponent::GetFacingRotationAtDistance(const USplineComponent* Spline, float Distance) const
{
	if (!Spline) return FRotator::ZeroRotator;
	const FVector Direction = Spline->GetDirectionAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
	return FRotator(0.f, Direction.Rotation().Yaw + FacingYawOffset, 0.f);
}

USplineComponent* UWHCartEscortComponent::ResolveRoute() const
{
	const AActor* Cart = GetOwner();
	if (!Cart) return nullptr;
	const AActor* Source = IsValid(RouteActor) ? RouteActor.Get() : nullptr;
	if (!Source && Room.IsValid()) Source = Room->GetOwner();
	if (!Source) Source = Cart->GetParentActor();
	if (!Source) Source = Cart->GetOwner();
	if (!Source) return nullptr;
	auto FindSpline = [](const AActor* Actor) -> USplineComponent*
	{
		if (!IsValid(Actor)) return nullptr;
		TInlineComponentArray<USplineComponent*> Splines(Actor);
		for (USplineComponent* Spline : Splines)
			if (IsValid(Spline) && Spline->GetFName() == TEXT("Route")) return Spline;
		for (USplineComponent* Spline : Splines)
			if (IsValid(Spline)) return Spline;
		return nullptr;
	};
	if (USplineComponent* Spline = FindSpline(Source)) return Spline;
	TInlineComponentArray<UChildActorComponent*> Children(Source);
	for (UChildActorComponent* Child : Children)
		if (IsValid(Child) && Child->GetFName() == TEXT("Route"))
			if (USplineComponent* Spline = FindSpline(Child->GetChildActor())) return Spline;
	for (UChildActorComponent* Child : Children)
		if (IsValid(Child))
			if (USplineComponent* Spline = FindSpline(Child->GetChildActor())) return Spline;
	return nullptr;
}

void UWHCartEscortComponent::BuildRouteFromWaypoints()
{
	USplineComponent* Spline = ResolveRoute();
	if (!Spline) return;
	AActor* RouteOwner = Room.IsValid() ? Room->GetOwner() : Spline->GetOwner();
	if (!RouteOwner) return;
	TInlineComponentArray<USceneComponent*> Components(RouteOwner);
	TArray<USceneComponent*> Points;
	for (USceneComponent* Component : Components)
		if (IsValid(Component) && Component != Spline
			&& Component->GetName().StartsWith(TEXT("CartPathPoint_"))) Points.Add(Component);
	if (Points.Num() < 2) return;
	Points.Sort([](const USceneComponent& A, const USceneComponent& B)
	{
		return A.GetName() < B.GetName();
	});
	Spline->ClearSplinePoints(false);
	for (USceneComponent* Point : Points)
		Spline->AddSplinePoint(Point->GetComponentLocation(), ESplineCoordinateSpace::World, false);
	Spline->UpdateSpline();
}

void UWHCartEscortComponent::InitializeAutomaticWaves()
{
	if (!bAutoWaveAtWaypoints || !WaveTriggers.IsEmpty() || !Room.IsValid()) return;
	AActor* RoomActor = Room->GetOwner();
	TInlineComponentArray<USceneComponent*> Components(RoomActor);
	TArray<USceneComponent*> Points;
	for (USceneComponent* Component : Components)
		if (IsValid(Component) && Component->GetName().StartsWith(TEXT("CartPathPoint_"))) Points.Add(Component);
	Points.Sort([](const USceneComponent& A, const USceneComponent& B) { return A.GetName() < B.GetName(); });
	if (Points.Num() < 3) return;
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> RoomSpawners(RoomActor);
	TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
	for (UWHRoomMonsterSpawnerComponent* Spawner : RoomSpawners)
		if (IsValid(Spawner) && Spawner->GetFName() != AmbientSpawnerComponentName) Spawners.Add(Spawner);
	Spawners.Sort([](const UWHRoomMonsterSpawnerComponent& A, const UWHRoomMonsterSpawnerComponent& B)
	{
		return A.GetName() < B.GetName();
	});
	const int32 Count = FMath::Min(Points.Num() - 2, Spawners.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		AutomaticWavePoints.Add(Points[Index + 1]);
		AutomaticWaveSpawners.Add(Spawners[Index]);
	}
	UE_LOG(LogTemp, Log, TEXT("[CartEscort] %s paired %d waypoint waves"), *GetNameSafe(GetOwner()), Count);
}

void UWHCartEscortComponent::ActivateAutomaticWave(int32 Index)
{
	if (!AutomaticWaveSpawners.IsValidIndex(Index) || ActivatedAutomaticWaves.Contains(Index)) return;
	ActivatedAutomaticWaves.Add(Index);
	if (UWHRoomMonsterSpawnerComponent* Spawner = AutomaticWaveSpawners[Index].Get()) Spawner->StartSpawning();
}

UWHRoomMonsterSpawnerComponent* UWHCartEscortComponent::FindSpawner(FName ComponentName) const
{
	AActor* RoomActor = Room.IsValid() ? Room->GetOwner() : nullptr;
	if (!RoomActor || ComponentName.IsNone()) return nullptr;
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(RoomActor);
	for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
		if (IsValid(Spawner) && Spawner->GetFName() == ComponentName) return Spawner;
	UE_LOG(LogTemp, Warning, TEXT("[CartEscort] Spawner %s missing on %s"), *ComponentName.ToString(), *GetNameSafe(RoomActor));
	return nullptr;
}

void UWHCartEscortComponent::ActivateWave(int32 Index)
{
	if (!WaveTriggers.IsValidIndex(Index)) return;
	UWHRoomMonsterSpawnerComponent* Spawner = FindSpawner(WaveTriggers[Index].SpawnerComponentName);
	if (!Spawner) return;
	ActivatedWaves.Add(Index);
	Spawner->StartSpawning();
}

void UWHCartEscortComponent::HandleAnyDamage(AActor*, float Damage, const UDamageType*, AController*, AActor*)
{
	ApplyCartDamage(Damage);
}

void UWHCartEscortComponent::ApplyCartDamage(float Damage)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || State != EWHCartEscortState::Escorting
		|| !FMath::IsFinite(Damage) || Damage <= 0.f) return;
	CurrentHealth = FMath::Max(0.f, CurrentHealth - Damage);
	OnRep_Health();
	GetOwner()->ForceNetUpdate();
	if (CurrentHealth <= 0.f) FinishFailure();
}

void UWHCartEscortComponent::FinishSuccess()
{
	if (State != EWHCartEscortState::Escorting) return;
	StopPush(nullptr);
	State = EWHCartEscortState::Arrived;
	if (UWHRoomMonsterSpawnerComponent* Ambient = FindSpawner(AmbientSpawnerComponentName)) Ambient->StopSpawning();
	for (int32 Index = 0; Index < WaveTriggers.Num(); ++Index)
		if (UWHRoomMonsterSpawnerComponent* Spawner = FindSpawner(WaveTriggers[Index].SpawnerComponentName)) Spawner->StopSpawning();
	for (const TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>& Spawner : AutomaticWaveSpawners)
		if (Spawner.IsValid()) Spawner->StopSpawning();
	if (RewardChestClass)
	{
		if (!IsValid(CartRewardChest)) SpawnLockedRewardChest();
		if (IsValid(CartRewardChest))
		{
			if (IsValid(RewardSpawnMarker))
			{
				CartRewardChest->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
				CartRewardChest->SetActorTransform(RewardSpawnMarker->GetActorTransform());
			}
			CartRewardChest->SetEscortRewardLocked(false);
			if (Room.IsValid()) Room->AddRoomActor(CartRewardChest);
		}
	}
	else UE_LOG(LogTemp, Warning, TEXT("[CartEscort] Reward chest class missing on %s"), *GetNameSafe(GetOwner()));
	OnRep_State();
	GetOwner()->ForceNetUpdate();
	if (Room.IsValid()) Room->CompleteRoom(EWHRoomCompletionResultType::Success);
}

void UWHCartEscortComponent::FinishFailure()
{
	StopPush(nullptr);
	State = EWHCartEscortState::Destroyed;
	if (IsValid(CartRewardChest)) CartRewardChest->Destroy();
	CartRewardChest = nullptr;
	if (UWHRoomMonsterSpawnerComponent* Ambient = FindSpawner(AmbientSpawnerComponentName)) Ambient->StopSpawning();
	for (int32 Index = 0; Index < WaveTriggers.Num(); ++Index)
		if (!ActivatedWaves.Contains(Index)) ActivateWave(Index);
	for (int32 Index = 0; Index < AutomaticWaveSpawners.Num(); ++Index)
		if (!ActivatedAutomaticWaves.Contains(Index)) ActivateAutomaticWave(Index);
	OnRep_State();
	GetOwner()->ForceNetUpdate();
	if (Room.IsValid())
		GetWorld()->GetTimerManager().SetTimer(FailureCheckTimer, this, &ThisClass::CheckFailureWaves, 1.f, true);
}

void UWHCartEscortComponent::CheckFailureWaves()
{
	if (!Room.IsValid() || Room->GetRoomState() != EWHRoomStateType::Active)
	{
		GetWorld()->GetTimerManager().ClearTimer(FailureCheckTimer);
		return;
	}
	for (const FWHCartWaveTrigger& Trigger : WaveTriggers)
		if (UWHRoomMonsterSpawnerComponent* Spawner = FindSpawner(Trigger.SpawnerComponentName))
			if (Spawner->HasPendingWaves()) return;
	for (const TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>& Spawner : AutomaticWaveSpawners)
		if (Spawner.IsValid() && Spawner->HasPendingWaves()) return;
	if (!Room->GetLivingRoomMonsters().IsEmpty()) return;
	GetWorld()->GetTimerManager().ClearTimer(FailureCheckTimer);
	Room->CompleteRoom(EWHRoomCompletionResultType::GiveUp);
}

void UWHCartEscortComponent::OnRep_State()
{
	if (GetOwner() && GetOwner()->HasAuthority())
		if (UWHDefenseTargetComponent* DefenseTarget = GetOwner()->FindComponentByClass<UWHDefenseTargetComponent>())
			DefenseTarget->SetTargetEnabled(State == EWHCartEscortState::Escorting);
	if (AWHCartActor* Cart = Cast<AWHCartActor>(GetOwner()))
	{
		Cart->RefreshHealthBar();
		Cart->RefreshPushMagicEffect();
		Cart->RefreshLockedChestShield();
		Cart->RefreshDestroyedVisual();
		Cart->RefreshClimbBlockers();
	}
	else if (State == EWHCartEscortState::Arrived)
	{
		PlayArrivalEffect();
	}
	OnEscortStateChanged(State);
	FText Message;
	switch (State)
	{
	case EWHCartEscortState::Escorting: Message = NSLOCTEXT("WHCartEscort", "Defend", "수레를 수호하세요"); break;
	case EWHCartEscortState::Arrived: Message = NSLOCTEXT("WHCartEscort", "Clear", "수레 호위 성공!"); break;
	case EWHCartEscortState::Destroyed: Message = NSLOCTEXT("WHCartEscort", "Failed", "수레가 파괴되었습니다. 보상을 받을 수 없습니다"); break;
	default: return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController() && PC->GetLocalPlayer())
			if (UGameInstance* GameInstance = PC->GetGameInstance())
				if (UMVVMGameSubsystem* MVVM = GameInstance->GetSubsystem<UMVVMGameSubsystem>())
					if (UWHToastViewModel* Toast = Cast<UWHToastViewModel>(MVVM->GetViewModelCollection()->FindFirstViewModelInstanceOfType(UWHToastViewModel::StaticClass())))
						Toast->ShowToast(Message);
	}
}

void UWHCartEscortComponent::OnRep_Pushing()
{
	if (AWHCartActor* Cart = Cast<AWHCartActor>(GetOwner())) Cart->RefreshPushMagicEffect();
	if (!bIsBeingPushed && GetWorld())
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
				if (PC->IsLocalController() && PC->GetPawn())
					if (UWHInteractionComponent* Interaction = PC->GetPawn()->FindComponentByClass<UWHInteractionComponent>())
						Interaction->ReleaseHoldIfTarget(this);
	OnPushChanged(bIsBeingPushed);
}

void UWHCartEscortComponent::OnRep_Health()
{
	if (AWHCartActor* Cart = Cast<AWHCartActor>(GetOwner())) Cart->RefreshHealthBar();
	OnCartHealthChanged(CurrentHealth, MaxHealth);
}
