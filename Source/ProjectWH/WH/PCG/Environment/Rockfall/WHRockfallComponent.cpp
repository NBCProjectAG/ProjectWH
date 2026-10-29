#include "WHRockfallComponent.h"

#include "WHFallingRock.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "WH/PCG/WHRoomComponent.h"

UWHRockfallComponent::UWHRockfallComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRockfallComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}
	RandomStream.Initialize(Seed == -1 ? FMath::Rand() : Seed);
	UWHRoomComponent* Room = Owner->FindComponentByClass<UWHRoomComponent>();
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[낙석] %s에 WHRoomComponent가 없습니다."), *GetNameSafe(Owner));
		return;
	}
	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
	HandleRoomStateChanged(Room);
}

void UWHRockfallComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RepeatTimerHandle);
	}
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHRockfallComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get() || bEndingPlay)
	{
		return;
	}
	if (Room->GetRoomState() != EWHRoomStateType::Active)
	{
		GetWorld()->GetTimerManager().ClearTimer(RepeatTimerHandle);
		return;
	}
	if (!bStartWithRoom || bAutomaticStarted)
	{
		return;
	}
	bAutomaticStarted = true;
	SpawnAutomaticWave();
	if (!bEndingPlay && Room->GetRoomState() == EWHRoomStateType::Active && RepeatInterval > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(RepeatTimerHandle, this, &ThisClass::SpawnAutomaticWave,
			FMath::Max(0.1f, RepeatInterval), true);
	}
}

void UWHRockfallComponent::SpawnAutomaticWave()
{
	TriggerRockfall(FName(*FString::Printf(TEXT("Automatic_%d"), ++AutomaticWaveNumber)));
}

void UWHRockfallComponent::StopRockfall()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld()) return;
	GetWorld()->GetTimerManager().ClearTimer(RepeatTimerHandle);
	// 중단 중 액터가 제거되어도 순회 중인 원본 배열에는 영향을 주지 않는다.
	const TArray<TWeakObjectPtr<AWHFallingRock>> Snapshot = SpawnedRocks;
	for (const TWeakObjectPtr<AWHFallingRock>& Rock : Snapshot)
	{
		if (Rock.IsValid()) Rock->StopTrap();
	}
}

int32 UWHRockfallComponent::TriggerRockfall(FName BatchId)
{
	AActor* Owner = GetOwner();
	UWHRoomComponent* Room = RoomComponent.Get();
	if (!Owner || !Owner->HasAuthority() || !Room || bEndingPlay
		|| Room->GetRoomState() != EWHRoomStateType::Active || bGeneratingBatch
		|| BatchId.IsNone() || TriggeredBatches.Contains(BatchId) || RockClasses.IsEmpty())
	{
		return 0;
	}
	TArray<UBoxComponent*> AllBoxes;
	Owner->GetComponents<UBoxComponent>(AllBoxes);
	TArray<UBoxComponent*> Areas;
	TArray<UBoxComponent*> KeepClearAreas;
	for (UBoxComponent* Box : AllBoxes)
	{
		if (Box->ComponentHasTag(TEXT("RockfallArea"))) Areas.Add(Box);
		if (Box->ComponentHasTag(TEXT("RockfallKeepClear"))) KeepClearAreas.Add(Box);
	}
	if (Areas.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[낙석] %s에 RockfallArea 태그의 Box가 없습니다."), *GetNameSafe(Owner));
		return 0;
	}
	SpawnedRocks.RemoveAll([](const TWeakObjectPtr<AWHFallingRock>& Rock) { return !Rock.IsValid(); });
	const int32 Limit = FMath::Clamp(MaxTotalRocks, 1, 12);
	const int32 Count = FMath::Min(FMath::Clamp(RocksPerBatch, 1, 7), FMath::Max(0, Limit - SpawnedRocks.Num()));
	if (Count <= 0) return 0;

	TGuardValue<bool> GenerationGuard(bGeneratingBatch, true);
	TriggeredBatches.Add(BatchId);
	int32 SpawnedCount = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (bEndingPlay || Room->GetRoomState() != EWHRoomStateType::Active) break;
		const TSubclassOf<AWHFallingRock> RockClass = RockClasses[Index % RockClasses.Num()];
		if (!RockClass) continue;
		const AWHFallingRock* Defaults = Cast<AWHFallingRock>(RockClass->GetDefaultObject());
		FVector Location;
		FRotator Rotation;
		if (!Defaults || !FindLandingPoint(Defaults, Areas, KeepClearAreas, Location, Rotation)) continue;
		FActorSpawnParameters Params;
		Params.Owner = Owner;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AWHFallingRock* Rock = GetWorld()->SpawnActor<AWHFallingRock>(RockClass, Location, Rotation, Params);
		if (!IsValid(Rock)) continue;
		Room->AddRoomActor(Rock);
		SpawnedRocks.Add(Rock);
		Rock->StartTrap();
		++SpawnedCount;
	}
	if (SpawnedCount == 0) TriggeredBatches.Remove(BatchId);
	UE_LOG(LogTemp, Log, TEXT("[낙석] %s / %s: %d개 생성"), *GetNameSafe(Owner), *BatchId.ToString(), SpawnedCount);
	return SpawnedCount;
}

bool UWHRockfallComponent::FindLandingPoint(const AWHFallingRock* Defaults, const TArray<UBoxComponent*>& Areas,
	const TArray<UBoxComponent*>& KeepClearAreas, FVector& OutLocation, FRotator& OutRotation)
{
	const FVector RockExtent = Defaults->GetRockHalfExtent();
	const double Radius = FVector(RockExtent.X, RockExtent.Y, 0.0).Size();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WHRockfallPlacement), false);
	// 위치 선정에서는 캐릭터를 무시하고, 착지 피해는 별도로 검사한다.
	for (TActorIterator<APawn> PawnIt(GetWorld()); PawnIt; ++PawnIt) Query.AddIgnoredActor(*PawnIt);
    // 바위 윗면을 바닥으로 잘못 선택하지 않도록 교체 가능한 낙석만 검사에서 제외한다.
    const auto CanOverlapRock = [this](const AWHFallingRock* Rock)
    {
        return bAllowLandingOnExistingRocks && IsValid(Rock) && !Rock->IsActorBeingDestroyed()
            && (Rock->GetRockState()==EWHRockfallStateType::Solid || Rock->GetRockState()==EWHRockfallStateType::Landed);
    };
    for (const auto& Existing : SpawnedRocks)
        if (CanOverlapRock(Existing.Get())) Query.AddIgnoredActor(Existing.Get());
	for (int32 Attempt = 0; Attempt < FMath::Clamp(PlacementAttempts, 1, 100); ++Attempt)
	{
		UBoxComponent* Area = Areas[RandomStream.RandRange(0, Areas.Num() - 1)];
		const FTransform AreaTransform = Area->GetComponentTransform();
		const FVector Extent = Area->GetUnscaledBoxExtent();
		const FVector Scale = Area->GetComponentScale().GetAbs();
		const double AvailableX = Extent.X - Radius / FMath::Max(Scale.X, 0.0001);
		const double AvailableY = Extent.Y - Radius / FMath::Max(Scale.Y, 0.0001);
		if (AvailableX <= 0.0 || AvailableY <= 0.0) continue;
		const FVector LocalPoint(RandomStream.FRandRange(-AvailableX, AvailableX), RandomStream.FRandRange(-AvailableY, AvailableY), 0.0);
		const FVector Top = AreaTransform.TransformPosition(LocalPoint + FVector(0.0, 0.0, Extent.Z));
		const FVector Bottom = AreaTransform.TransformPosition(LocalPoint - FVector(0.0, 0.0, Extent.Z)) - FVector(0.0, 0.0, 1000.0);
		FHitResult FloorHit;
		if (!GetWorld()->LineTraceSingleByChannel(FloorHit, Top, Bottom, ECC_Visibility, Query) || FloorHit.ImpactNormal.Z < 0.9) continue;
		const FVector LocalHit = AreaTransform.InverseTransformPosition(FloorHit.ImpactPoint);
		if (FMath::Abs(LocalHit.Z) > Extent.Z + 10.0) continue;
		const FVector Point = FloorHit.ImpactPoint + FVector(0.0, 0.0, 1.0);
		bool bRejected = false;
		// 보호할 통로에 바위의 외곽이 걸치는 배치도 제외한다.
		for (UBoxComponent* KeepClear : KeepClearAreas)
		{
			const FVector Delta = Point - KeepClear->Bounds.Origin;
			const FVector SafeExtent = KeepClear->Bounds.BoxExtent;
			if (FMath::Abs(Delta.X) <= SafeExtent.X + Radius && FMath::Abs(Delta.Y) <= SafeExtent.Y + Radius)
			{
				bRejected = true;
				break;
			}
		}
		if (bRejected) continue;
		// 경고 중인 바위도 착지 위치를 점유한 것으로 취급한다.
		for (const TWeakObjectPtr<AWHFallingRock>& Existing : SpawnedRocks)
		{
			if (!Existing.IsValid() || CanOverlapRock(Existing.Get())) continue;
			const FVector OtherExtent = Existing->GetRockHalfExtent();
			const double OtherRadius = FVector(OtherExtent.X, OtherExtent.Y, 0.0).Size();
			const double RequiredDistance = Radius + OtherRadius + FMath::Max(0.f, MinimumSpacing);
			if ((Point - Existing->GetActorLocation()).SizeSquared2D() < FMath::Square(RequiredDistance))
			{
				bRejected = true;
				break;
			}
		}
		if (bRejected) continue;
		const FRotator Rotation(0.0, RandomStream.FRandRange(-180.f, 180.f), 0.0);
		const FVector Center = Point + FVector(0.0, 0.0, RockExtent.Z);
		if (GetWorld()->OverlapBlockingTestByChannel(Center, Rotation.Quaternion(), ECC_Pawn,
			FCollisionShape::MakeBox(RockExtent - FVector(1.0)), Query)) continue;
		OutLocation = Point;
		OutRotation = Rotation;
		return true;
	}
	return false;
}
