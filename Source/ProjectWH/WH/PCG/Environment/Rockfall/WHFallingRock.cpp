#include "WHFallingRock.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/Environment/Breakables/WHBreakableComponent.h"

namespace
{
	// 여러 바위가 동시에 깨져도 컴포넌트 수가 과하게 늘지 않도록 막는다.
	constexpr int32 MaxBreakPieceCount = 20;
}

AWHFallingRock::AWHFallingRock()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetReplicateMovement(true);
	bNetUseOwnerRelevancy = true;
	bStartOnRoomStart = false;
	SpawnerGroupNumber = 0;
	TargetPolicy = EWHTrapTargetPolicy::PlayersOnly;
	EffectBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EffectBounds->SetCanEverAffectNavigation(false);

	RockMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RockMesh"));
	RockMesh->SetupAttachment(EffectBounds);
	RockMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RockMesh->SetCanEverAffectNavigation(false);
	WarningMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarningMesh"));
	WarningMesh->SetupAttachment(EffectBounds);
	WarningMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WarningMesh->SetCanEverAffectNavigation(false);
	WarningMesh->SetCastShadow(false);
	TerrainBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("TerrainBounds"));
	TerrainBounds->SetupAttachment(EffectBounds);
	TerrainBounds->SetCollisionProfileName(TEXT("BlockAll"));
	TerrainBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TerrainBounds->SetGenerateOverlapEvents(false);
	TerrainBounds->SetCanEverAffectNavigation(false);
	TerrainBounds->SetUseSystemDefaultObstacleAreaClass();
	GroundMarkMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundMarkMesh"));
	GroundMarkMesh->SetupAttachment(EffectBounds);
	GroundMarkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GroundMarkMesh->SetCanEverAffectNavigation(false);
	GroundMarkMesh->SetCastShadow(false);
	
	Breakable = CreateDefaultSubobject<UWHBreakableComponent>(
	TEXT("Breakable"));

	// 기본값: 낮게 튀는 큰 파편과 넓게 튀는 잔돌.
	FWHRockDebrisGroupStruct LargePieces;
	LargePieces.Count = 4;
	LargePieces.SizeRatioRange = FVector2D(0.22, 0.3);
	LargePieces.SpreadAngle = 35.f;
	LargePieces.SpeedRange = FVector2D(250.0, 400.0);
	LargePieces.SpawnRadiusRatio = 0.35f;
	FWHRockDebrisGroupStruct SmallPieces;
	SmallPieces.Count = 6;
	SmallPieces.SizeRatioRange = FVector2D(0.06, 0.12);
	SmallPieces.SpreadAngle = 55.f;
	SmallPieces.SpeedRange = FVector2D(350.0, 550.0);
	SmallPieces.SpawnRadiusRatio = 0.4f;
	BreakDebrisGroups = { LargePieces, SmallPieces };

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		RockMesh->SetStaticMesh(Cube.Object);
		WarningMesh->SetStaticMesh(Cube.Object);
		GroundMarkMesh->SetStaticMesh(Cube.Object);
	}
}

void AWHFallingRock::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHFallingRock, RockState);
}

void AWHFallingRock::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	ApplySelectedRockMesh();
	UpdateRockVisual();
}

void AWHFallingRock::BeginPlay()
{
	Super::BeginPlay();
	RefreshGeometry();
	ApplyState();
}

void AWHFallingRock::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(WarningTimerHandle);
	GetWorldTimerManager().ClearTimer(TerrainTimerHandle);
	GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
	GetWorldTimerManager().ClearTimer(DormancyTimerHandle);
	ClearBreakDebris();
	Super::EndPlay(EndPlayReason);
}

double AWHFallingRock::GetServerTime() const
{
	if (const AGameStateBase* GameState = GetWorld()->GetGameState<AGameStateBase>())
	{
		return GameState->GetServerWorldTimeSeconds();
	}
	return GetWorld()->GetTimeSeconds();
}

void AWHFallingRock::RefreshGeometry()
{
	const FVector Extent = GetRockHalfExtent();
	TerrainBounds->SetBoxExtent(Extent);
	TerrainBounds->SetRelativeLocation(FVector(0.0, 0.0, Extent.Z));
	WarningMesh->SetRelativeLocation(FVector(0.0, 0.0, 2.0));
	WarningMesh->SetRelativeScale3D(FVector(Extent.X / 50.0, Extent.Y / 50.0, 0.02));
	GroundMarkMesh->SetRelativeLocation(FVector(0.0, 0.0, 1.0));
	GroundMarkMesh->SetRelativeScale3D(FVector(Extent.X / 50.0, Extent.Y / 50.0, 0.005));
	if (const UStaticMesh* Mesh = RockMesh->GetStaticMesh())
	{
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		MeshOrigin = Bounds.Origin;
		const FVector SourceExtent = Bounds.BoxExtent.ComponentMax(FVector(0.01));
		const FVector BaseScale(Extent.X / SourceExtent.X,Extent.Y / SourceExtent.Y,Extent.Z / SourceExtent.Z);
		FVector VisualMultiplier = RockVisualScaleMultiplier.ComponentMax(FVector(0.01));

		if (const FWHRockMeshVariantStruct* Option = GetSelectedRockMeshOption())
		{
			VisualMultiplier = VisualMultiplier * Option->ScaleMultiplier.ComponentMax(FVector(0.01));
		}

		VisualScale = BaseScale * VisualMultiplier;

		RockMesh->SetRelativeScale3D(VisualScale);
	}
}

void AWHFallingRock::StartBehavior()
{
	if (!HasAuthority() || bEndingPlay)
	{
		return;
	}
	bCyclesEnabled = IsReusableTerrain();
	if (bCyclesEnabled) SetLifeSpan(0.f);
	BeginCycle();
}

bool AWHFallingRock::IsOwningRoomActive() const
{
	AActor* RoomActor = RoomActorOverride ? RoomActorOverride.Get() : GetParentActor();
	if (!RoomActor) RoomActor = GetOwner();
	const UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr;
	return Room && Room->GetRoomState() == EWHRoomStateType::Active;
}

void AWHFallingRock::BeginCycle()
{
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed() || !IsOwningRoomActive()
		|| (IsReusableTerrain() && !bCyclesEnabled)
		|| (RockState.State != EWHRockfallStateType::Inactive && RockState.State != EWHRockfallStateType::Broken))
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
	bAllowImpactDamage = true;
	FWHRockfallStateStruct Next = RockState;
	Next.State = EWHRockfallStateType::Warning;
	++Next.Generation;
	Next.MeshVariantIndex = SelectRandomRockMeshIndex();
	Next.VisualYaw = IsReusableTerrain() ? FMath::FRandRange(-180.f, 180.f) : 0.f;
	CommitRockState(Next);
	SetTrapPhase(EWHTrapPhase::Warning);
	if (!bAllowImpactDamage || bEndingPlay || IsActorBeingDestroyed() || RockState.State != EWHRockfallStateType::Warning)
	{
		return;
	}
	GetWorldTimerManager().SetTimer(WarningTimerHandle, this, &ThisClass::BeginFalling,
		FMath::Max(0.1f, WarningDuration), false);
}

void AWHFallingRock::StopBehavior()
{
	bAllowImpactDamage = false;
	bCyclesEnabled = false;
	GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
	if (!bEndingPlay && HasAuthority()) SetNetDormancy(DORM_Awake);
	// 경고 중에는 취소하고, 이미 낙하 중이면 피해 없이 착지한다.
	if (RockState.State == EWHRockfallStateType::Warning)
	{
		GetWorldTimerManager().ClearTimer(WarningTimerHandle);
		if (!bEndingPlay && !IsActorBeingDestroyed() && IsReusableTerrain())
		{
			ChangeRockState(RockState.bHasGroundMark ? EWHRockfallStateType::Broken : EWHRockfallStateType::Inactive);
		}
		else if (!bEndingPlay && !IsActorBeingDestroyed())
		{
			Destroy();
		}
	}
}

void AWHFallingRock::BeginFalling()
{
	if (HasAuthority() && !bEndingPlay && RockState.State == EWHRockfallStateType::Warning)
	{
		ChangeRockState(EWHRockfallStateType::Falling);
	}
}

void AWHFallingRock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateRockVisual();
		UpdateBreakDebris();
	}
	if (HasAuthority() && RockState.State == EWHRockfallStateType::Falling
		&& GetServerTime() - RockState.StartedAt >= FMath::Max(0.1f, FallDuration))
	{
		LandRock();
	}
}

void AWHFallingRock::UpdateRockVisual()
{
	FVector Center(0.0, 0.0, GetRockHalfExtent().Z);
	FRotator Rotation(0.0, RockState.VisualYaw, 0.0);
	if (RockState.State == EWHRockfallStateType::Falling)
	{
		const double Alpha = FMath::Clamp((GetServerTime() - RockState.StartedAt)
			/ FMath::Max(0.1f, FallDuration), 0.0, 1.0);
		Center.Z += FallHeight * (1.0 - Alpha * Alpha);
		const double Remaining = 1.0 - Alpha;
		Rotation = FRotator(25.0 * Remaining, RockState.VisualYaw + 90.0 * Remaining, 10.0 * Remaining);
	}
	Center += RockVisualOffset;
	
	if (const FWHRockMeshVariantStruct* Option =
	GetSelectedRockMeshOption())
	{
		Center += Option->Offset;
	}

	RockMesh->SetRelativeRotation(Rotation);
	RockMesh->SetRelativeLocation(Center - Rotation.RotateVector(MeshOrigin * VisualScale));
}

void AWHFallingRock::ChangeRockState(EWHRockfallStateType NewState)
{
	FWHRockfallStateStruct Next = RockState;
	Next.State = NewState;
	CommitRockState(Next);
}

void AWHFallingRock::CommitRockState(FWHRockfallStateStruct NewState)
{
	if (!HasAuthority() || bEndingPlay)
	{
		return;
	}
	// 휴면을 해제한 다음 복제 상태를 변경한다.
	GetWorldTimerManager().ClearTimer(DormancyTimerHandle);
	SetNetDormancy(DORM_Awake);
	NewState.StartedAt = GetServerTime();
	RockState = NewState;
	ApplyState();
	ForceNetUpdate();
	if (IsReusableTerrain() && !bEndingPlay)
	{
		// 공통 함정의 상태 변경까지 끝난 뒤 안정 상태를 휴면시킨다.
		GetWorldTimerManager().SetTimer(DormancyTimerHandle, this, &ThisClass::SleepIfStable, 0.25f, false);
	}
}

void AWHFallingRock::SleepIfStable()
{
	if (HasAuthority() && !bEndingPlay && IsReusableTerrain()
		&& (RockState.State == EWHRockfallStateType::Inactive || RockState.State == EWHRockfallStateType::Solid
			|| RockState.State == EWHRockfallStateType::Broken))
	{
		SetNetDormancy(DORM_DormantAll);
	}
}

bool AWHFallingRock::ExecuteBreak(FVector Direction)
{
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed() || !IsReusableTerrain()
		|| !bCyclesEnabled || !IsOwningRoomActive() || RockState.State != EWHRockfallStateType::Solid)
	{
		return false;
	}
	FWHRockfallStateStruct Next = RockState;
	Next.State = EWHRockfallStateType::Broken;
	Next.bHasGroundMark = true;
	Next.BreakGeneration = Next.Generation;
	Next.BrokenAt = GetServerTime();
	Next.BreakDirection = Direction.IsNearlyZero() ? FVector::UpVector : Direction.GetSafeNormal();
	CommitRockState(Next);
	if (bCyclesEnabled && !bEndingPlay && !IsActorBeingDestroyed() && IsOwningRoomActive()
		&& RockState.State == EWHRockfallStateType::Broken)
	{
		GetWorldTimerManager().SetTimer(RespawnTimerHandle, this, &ThisClass::BeginCycle,
			FMath::Max(0.1f, RespawnDelay), false);
	}
	return true;
}

bool AWHFallingRock::NotifyAttackHit(AActor* Attacker,const FVector& HitLocation,const FVector& AttackDirection)
{
	FWHBreakRequestStruct Request;
	Request.Source = UWHBreakableComponent::GetAttackSource(Attacker);
	Request.InstigatorActor = Attacker;
	Request.HitLocation = HitLocation;
	Request.Direction = AttackDirection;

	return TryBreakByRequest(Request);
}

void AWHFallingRock::OnRep_RockState()
{
	ApplyState();
}

void AWHFallingRock::ApplyState()
{
	ApplySelectedRockMesh();
	const EWHRockfallStateType State = RockState.State;
	const bool bFalling = State == EWHRockfallStateType::Falling;
	const bool bLanded = State == EWHRockfallStateType::Landed || State == EWHRockfallStateType::Solid;
	WarningMesh->SetVisibility(State == EWHRockfallStateType::Warning || bFalling);
	RockMesh->SetVisibility(bFalling || bLanded);
	GroundMarkMesh->SetVisibility(RockState.bHasGroundMark);
	const bool bSolid = LandingMode == EWHRockfallLandingModeType::Terrain && State == EWHRockfallStateType::Solid;
	TerrainBounds->SetCanEverAffectNavigation(false);
	TerrainBounds->bDynamicObstacle = bNavigationObstacleOnly;
	TerrainBounds->SetRelativeRotation(FRotator(0.0, RockState.VisualYaw, 0.0));
	TerrainBounds->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	TerrainBounds->SetCanEverAffectNavigation(bSolid && HasAuthority());
	UpdateRockVisual();
	SetActorTickEnabled(bFalling);
	if (!bReceivedInitialState)
	{
		LastVisualizedBreakGeneration = RockState.BreakGeneration;
		bReceivedInitialState = true;
	}
	else if (RockState.BreakGeneration > LastVisualizedBreakGeneration)
	{
		LastVisualizedBreakGeneration = RockState.BreakGeneration;
		// 서버 시각 추정의 작은 오차 때문에 막 발생한 연출을 누락하지 않는다.
		const double Age = FMath::Max(0.0, GetServerTime() - RockState.BrokenAt);
		// 낙하형 착지 파괴는 바닥 흔적 없이 파편만 남긴다.
		if (GetNetMode() != NM_DedicatedServer && Age <= 1.0)
		{
			SpawnBreakDebris();
			if (BreakEffect)
			{
				// 여러 바위가 연달아 깨져도 컴포넌트를 재사용한다.
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BreakEffect, GetActorLocation(), GetActorRotation(),
					FVector(1.f), true, true, ENCPoolMethod::AutoRelease);
			}
			ReceiveRockBroken(RockState.BreakDirection);
		}
	}
}

void AWHFallingRock::SpawnBreakDebris()
{
	ClearBreakDebris();
	if (GetNetMode() == NM_DedicatedServer || !RockMesh->GetStaticMesh()) return;
	DebrisStartedAt = RockState.BrokenAt;
	const FVector Extent = GetRockHalfExtent();
	const double RockSize = Extent.GetMax();
	// 묶음에 메시가 없으면 바위 후보 메시를 섞어 쓴다. BP가 이미 참조하는 메시라 추가 로드는 없다.
	TArray<UStaticMesh*> RockPieceMeshes;
	RockPieceMeshes.Add(RockMesh->GetStaticMesh());
	for (const FWHRockMeshVariantStruct& Option : RockMeshOptions)
	{
		if (IsValid(Option.Mesh.Get())) RockPieceMeshes.AddUnique(Option.Mesh.Get());
	}
	for (const FWHRockDebrisGroupStruct& Group : BreakDebrisGroups)
	{
		TArray<UStaticMesh*> GroupMeshes;
		for (UStaticMesh* Mesh : Group.Meshes)
		{
			if (IsValid(Mesh)) GroupMeshes.AddUnique(Mesh);
		}
		const TArray<UStaticMesh*>& PieceMeshes = GroupMeshes.IsEmpty() ? RockPieceMeshes : GroupMeshes;
		for (int32 GroupIndex = 0; GroupIndex < Group.Count && BreakDebris.Num() < MaxBreakPieceCount; ++GroupIndex)
		{
			UStaticMesh* PieceMesh = PieceMeshes[FMath::RandRange(0, PieceMeshes.Num() - 1)];
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
			Piece->SetMobility(EComponentMobility::Movable);
			Piece->SetStaticMesh(PieceMesh);
			if (PieceMesh == RockMesh->GetStaticMesh())
			{
				for (int32 MaterialIndex = 0; MaterialIndex < RockMesh->GetNumMaterials(); ++MaterialIndex)
				{
					Piece->SetMaterial(MaterialIndex, RockMesh->GetMaterial(MaterialIndex));
				}
			}
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->SetCanEverAffectNavigation(false);
			Piece->SetCastShadow(false);
			Piece->SetupAttachment(EffectBounds);
			Piece->RegisterComponent();
			const double Radius = Group.SpawnRadiusRatio;
			const FVector LocalOffset(FMath::FRandRange(-Radius, Radius) * Extent.X, FMath::FRandRange(-Radius, Radius) * Extent.Y,
				FMath::FRandRange(1.0 - Radius, 1.0 + Radius) * Extent.Z);
			// 파괴 방향을 축으로 SpreadAngle 안에서 무작위로 튄다.
			const FVector Direction = FMath::VRandCone(RockState.BreakDirection, FMath::DegreesToRadians(Group.SpreadAngle));
			const double Speed = FMath::Max(0.0, FMath::FRandRange(Group.SpeedRange.X, Group.SpeedRange.Y));
			// 조각마다 메시 크기가 달라서 바위 크기 기준으로 맞춘다.
			const double SizeRatio = FMath::Max(0.01, FMath::FRandRange(Group.SizeRatioRange.X, Group.SizeRatioRange.Y));
			const double MeshSize = FMath::Max(PieceMesh->GetBounds().BoxExtent.GetMax(), 1.0);
			BreakDebris.Add(Piece);
			DebrisStartPositions.Add(GetActorTransform().TransformPosition(LocalOffset));
			DebrisVelocities.Add(Direction * Speed);
			DebrisScales.Add(RockSize * SizeRatio / MeshSize);
		}
	}
	UpdateBreakDebris();
	SetActorTickEnabled(!BreakDebris.IsEmpty() || RockState.State == EWHRockfallStateType::Falling);
}

void AWHFallingRock::UpdateBreakDebris()
{
	if (BreakDebris.IsEmpty()) return;
	const double Age = FMath::Max(0.0, GetServerTime() - DebrisStartedAt);
	const double Lifetime = FMath::Max(0.1f, BreakDebrisLifetime);
	if (Age >= Lifetime)
	{
		ClearBreakDebris();
		if (RockState.State != EWHRockfallStateType::Falling) SetActorTickEnabled(false);
		return;
	}
	const double Shrink = 1.0 - Age / Lifetime;
	// 파편이 바닥을 뚫고 내려가지 않고 바닥 위에서 줄어들며 사라진다.
	const double GroundZ = GetActorLocation().Z;
	for (int32 Index = 0; Index < BreakDebris.Num(); ++Index)
	{
		FVector PieceLocation = DebrisStartPositions[Index] + DebrisVelocities[Index] * Age
			+ FVector(0.0, 0.0, -490.0 * Age * Age);
		PieceLocation.Z = FMath::Max(PieceLocation.Z, GroundZ);
		BreakDebris[Index]->SetWorldLocation(PieceLocation);
		BreakDebris[Index]->SetWorldRotation(FRotator(Age * 140.0, Index * 45.0 + Age * 190.0, Age * 80.0));
		BreakDebris[Index]->SetWorldScale3D(FVector(DebrisScales[Index] * Shrink));
	}
}

void AWHFallingRock::ClearBreakDebris()
{
	for (UStaticMeshComponent* Piece : BreakDebris)
	{
		if (IsValid(Piece)) Piece->DestroyComponent();
	}
	BreakDebris.Reset();
	DebrisStartPositions.Reset();
	DebrisVelocities.Reset();
	DebrisScales.Reset();
}

void AWHFallingRock::ApplyImpactDamage()
{
	const FVector Extent = GetRockHalfExtent();
	const FVector Center = TerrainBounds->GetComponentLocation();
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WHRockfallImpact), false, this);
	TArray<FOverlapResult> DetectedTargets;
	GetWorld()->OverlapMultiByObjectType(DetectedTargets, Center, TerrainBounds->GetComponentQuat(), ObjectQuery,
		FCollisionShape::MakeBox(Extent), Query);
	TSet<AActor*> ProcessedTargets;
	for (const FOverlapResult& Result : DetectedTargets)
	{
		if (bEndingPlay || IsActorBeingDestroyed() || !bAllowImpactDamage)
		{
			break;
		}
		AActor* Target = Result.GetActor();
		if (IsValid(Target) && !ProcessedTargets.Contains(Target))
		{
			ProcessedTargets.Add(Target);
			ApplyTrapEffect(Target);
		}
	}
}

void AWHFallingRock::LandRock()
{
	if (bEndingPlay || RockState.State != EWHRockfallStateType::Falling)
	{
		return;
	}
	FWHRockfallStateStruct Next = RockState;
	Next.State = EWHRockfallStateType::Landed;
	Next.bHasGroundMark = false;
	if (LandingMode == EWHRockfallLandingModeType::DamageOnly)
	{
		// 낙하형은 땅에 박히지 않고 착지 즉시 부서진다.
		Next.State = EWHRockfallStateType::Broken;
		Next.BreakGeneration = Next.Generation;
		Next.BrokenAt = GetServerTime();
		Next.BreakDirection = FVector::UpVector;
	}
	CommitRockState(Next);
	if (bAllowImpactDamage)
	{
		SetTrapPhase(EWHTrapPhase::Active);
		if (bAllowImpactDamage)
		{
			ApplyImpactDamage();
		}
	}
	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	SetTrapPhase(EWHTrapPhase::Cooldown);
	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	if (LandingMode == EWHRockfallLandingModeType::DamageOnly)
	{
		// 클라이언트 파편은 액터 제거와 함께 지워지므로 연출 시간만큼 남겨 둔다.
		SetLifeSpan(FMath::Max(DamageOnlyLifetime, BreakDebrisLifetime + 0.2f));
		return;
	}
	GetWorldTimerManager().SetTimer(TerrainTimerHandle, this, &ThisClass::TryEnableTerrainCollision, 0.1f, true);
	TryEnableTerrainCollision();
}

void AWHFallingRock::TryEnableTerrainCollision()
{
	if (bEndingPlay || RockState.State != EWHRockfallStateType::Landed)
	{
		GetWorldTimerManager().ClearTimer(TerrainTimerHandle);
		return;
	}
	const FVector Extent = GetRockHalfExtent();
	const FVector Center = TerrainBounds->GetComponentLocation();
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WHRockfallTerrain), false, this);
	TArray<FOverlapResult> DetectedPawns;
	GetWorld()->OverlapMultiByObjectType(DetectedPawns, Center, TerrainBounds->GetComponentQuat(), ObjectQuery,
		FCollisionShape::MakeBox(Extent), Query);
	if (!DetectedPawns.IsEmpty())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(TerrainTimerHandle);
	ChangeRockState(EWHRockfallStateType::Solid);
}

bool AWHFallingRock::TryBreakByRequest(
	const FWHBreakRequestStruct& Request)
{
	if (!HasAuthority()
		|| !IsValid(Breakable.Get())
		|| !Breakable->CanAcceptBreakRequest(Request))
	{
		return false;
	}

	// 기존 BP에 설정된 클래스 제한도 함께 유지한다.
	if (UWHBreakableComponent::IsAttackSource(Request.Source)
		&& AllowedBreakerClass
		&& !Request.InstigatorActor->IsA(AllowedBreakerClass))
	{
		return false;
	}

	return ExecuteBreak(Request.Direction);
}

bool AWHFallingRock::BreakRock(FVector Direction)
{
	// 기존 함수도 조건을 우회하지 않고 기믹 요청으로 처리한다.
	FWHBreakRequestStruct Request;
	Request.Source = EWHBreakSourceType::Gimmick;
	Request.InstigatorActor = this;
	Request.HitLocation = GetActorLocation();
	Request.Direction = Direction;

	return TryBreakByRequest(Request);
}

int32 AWHFallingRock::SelectRandomRockMeshIndex() const
{
	TArray<int32> ValidIndices;

	for (int32 Index = 0; Index < RockMeshOptions.Num(); ++Index)
	{
		if (IsValid(RockMeshOptions[Index].Mesh.Get()))
		{
			ValidIndices.Add(Index);
		}
	}

	if (ValidIndices.IsEmpty())
	{
		return INDEX_NONE;
	}

	return ValidIndices[
		FMath::RandRange(0, ValidIndices.Num() - 1)];
}

void AWHFallingRock::ApplySelectedRockMesh()
{
	if (const FWHRockMeshVariantStruct* Option =
		GetSelectedRockMeshOption())
	{
		UStaticMesh* SelectedMesh = Option->Mesh.Get();

		if (RockMesh->GetStaticMesh() != SelectedMesh)
		{
			RockMesh->SetStaticMesh(SelectedMesh);
		}
	}

	// 같은 메시여도 후보별 배율과 위치 설정이 다를 수 있다.
	RefreshGeometry();
}

const FWHRockMeshVariantStruct*
AWHFallingRock::GetSelectedRockMeshOption() const
{
	const bool bEditorPreview =
		GetWorld() && !GetWorld()->IsGameWorld();

	const int32 SelectedIndex = bEditorPreview
		? PreviewMeshVariantIndex
		: RockState.MeshVariantIndex;

	if (!RockMeshOptions.IsValidIndex(SelectedIndex))
	{
		return nullptr;
	}

	const FWHRockMeshVariantStruct& Option =
		RockMeshOptions[SelectedIndex];

	return IsValid(Option.Mesh.Get()) ? &Option : nullptr;
}