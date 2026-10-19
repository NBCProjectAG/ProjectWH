#include "WHPhaseRockfallComponent.h"

#include "WHFallingRock.h"
#include "WHRockfallComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "WH/PCG/RoomTraps/WHRandomFloorTrapController.h"
#include "WH/PCG/WHRoomComponent.h"

UWHPhaseRockfallComponent::UWHPhaseRockfallComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHPhaseRockfallComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* RoomActor = GetOwner();
	if (!RoomActor || !RoomActor->HasAuthority()) return;
	PhaseComponent = RoomActor->FindComponentByClass<UWHRoomPhaseComponent>();
	RoomComponent = RoomActor->FindComponentByClass<UWHRoomComponent>();
	AttackSpawner = RoomActor->FindComponentByClass<UWHRockfallComponent>();
	if (!PhaseComponent.IsValid() || !RoomComponent.IsValid() || !AttackSpawner.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[페이즈 낙석] %s: 페이즈, 방, 공격용 낙석 컴포넌트가 필요합니다."), *GetNameSafe(RoomActor));
		return;
	}
	RandomStream.Initialize(Seed == -1 ? FMath::Rand() : Seed);
	PhaseComponent->OnPhaseChanged.AddDynamic(this, &ThisClass::HandlePhaseChanged);
	RoomComponent->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
	ApplyPhase(PhaseComponent->GetCurrentPhase());
}

void UWHPhaseRockfallComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	bRunning = false;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(AttackTimerHandle);
	if (PhaseComponent.IsValid()) PhaseComponent->OnPhaseChanged.RemoveDynamic(this, &ThisClass::HandlePhaseChanged);
	if (RoomComponent.IsValid()) RoomComponent->OnRoomStateChanged.RemoveAll(this);
	// 방 소속 액터의 종료와 정리는 기존 방 수명 주기에 맡긴다.
	Super::EndPlay(EndPlayReason);
}

void UWHPhaseRockfallComponent::HandlePhaseChanged(EWHRoomPhaseType PreviousPhase, EWHRoomPhaseType NewPhase)
{
	(void)PreviousPhase;
	ApplyPhase(NewPhase);
}

void UWHPhaseRockfallComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get()) return;
	if (PhaseComponent.IsValid()) ApplyPhase(PhaseComponent->GetCurrentPhase());
}

void UWHPhaseRockfallComponent::ApplyPhase(EWHRoomPhaseType Phase)
{
	if (bEndingPlay || !GetOwner() || !GetOwner()->HasAuthority() || !RoomComponent.IsValid()) return;
	if (RoomComponent->GetRoomState() != EWHRoomStateType::Active || Phase == EWHRoomPhaseType::Finished)
	{
		StopGimmick();
		return;
	}
	if (!bAutoStartWithPhase) return;
	if (Phase != EWHRoomPhaseType::Phase2 && Phase != EWHRoomPhaseType::Phase3) return;
	StartGimmick();
	// 3페이즈에서도 기존 기둥과 공격용 타이머를 그대로 유지한다.
	if (bRunning && bStartFloorTrapsInPhase3 && Phase == EWHRoomPhaseType::Phase3) StartFloorTraps();
}

bool UWHPhaseRockfallComponent::StartGimmick()
{
	if (bEndingPlay || !GetOwner() || !GetOwner()->HasAuthority() || !RoomComponent.IsValid()
		|| !AttackSpawner.IsValid() || !PhaseComponent.IsValid()
		|| RoomComponent->GetRoomState() != EWHRoomStateType::Active
		|| PhaseComponent->GetCurrentPhase() == EWHRoomPhaseType::Finished) return false;
	if (!bRunning)
	{
		const AWHFallingRock* Defaults = PillarClass ? PillarClass.GetDefaultObject() : nullptr;
		if (!Defaults || !Defaults->IsReusableTerrain())
		{
			UE_LOG(LogTemp, Error, TEXT("[페이즈 낙석] %s: 재사용 지형형 BP를 Pillar Class에 지정해야 합니다."), *GetNameSafe(GetOwner()));
			return false;
		}
		bRunning = true;
		Pillars.RemoveAll([](const TWeakObjectPtr<AWHFallingRock>& Rock) { return !Rock.IsValid(); });
		SpawnPillars();
		if (!bRunning || bEndingPlay) return false;
		// 구간을 나누어 다시 시작해도 기존 기둥의 재낙하 기능을 재개한다.
		for (const TWeakObjectPtr<AWHFallingRock>& Rock : Pillars)
		{
			if (!bRunning || bEndingPlay) return false;
			if (Rock.IsValid()) Rock->StartTrap();
		}
		SpawnAttackWave();
		if (!bRunning || bEndingPlay) return false;
		GetWorld()->GetTimerManager().SetTimer(AttackTimerHandle, this, &ThisClass::SpawnAttackWave,
			FMath::Max(0.1f, AttackInterval), true);
	}
	return bRunning;
}

void UWHPhaseRockfallComponent::SpawnPillars()
{
	TArray<USceneComponent*> Components;
	GetOwner()->GetComponents<USceneComponent>(Components);
	TArray<USceneComponent*> Slots;
	for (USceneComponent* Component : Components)
	{
		if (Component->ComponentHasTag(SlotComponentTag)) Slots.Add(Component);
	}
	Slots.Sort([](const USceneComponent& A, const USceneComponent& B) { return A.GetName() < B.GetName(); });
	const int32 Wanted = FMath::Clamp(PillarCount, 1, 10);
	const FVector Extent = PillarClass.GetDefaultObject()->GetRockHalfExtent();
	const double Radius = FVector(Extent.X, Extent.Y, 0.0).Size();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WHRockPillarSlots), false);
	for (TActorIterator<APawn> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	while (!Slots.IsEmpty() && Pillars.Num() < Wanted && bRunning && !bEndingPlay)
	{
		const int32 Pick = RandomStream.RandRange(0, Slots.Num() - 1);
		USceneComponent* Slot = Slots[Pick];
		Slots.RemoveAtSwap(Pick);
		const FVector Point = Slot->GetComponentLocation();
		bool bOccupied = false;
		for (const TWeakObjectPtr<AWHFallingRock>& Existing : Pillars)
		{
			if (Existing.IsValid() && FVector::DistSquared2D(Point, Existing->GetActorLocation()) < FMath::Square(Radius * 2.0 + 50.0))
			{
				bOccupied = true;
				break;
			}
		}
		if (bOccupied || GetWorld()->OverlapBlockingTestByChannel(Point + FVector(0.0, 0.0, Extent.Z),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeBox(FVector(Radius, Radius, Extent.Z - 1.0)), Query)) continue;
		FActorSpawnParameters Params;
		Params.Owner = GetOwner();
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AWHFallingRock* Rock = GetWorld()->SpawnActor<AWHFallingRock>(PillarClass, Point, Slot->GetComponentRotation(), Params);
		if (!IsValid(Rock)) continue;
		Pillars.Add(Rock);
		RoomComponent->AddRoomActor(Rock);
		Rock->StartTrap();
	}
	UE_LOG(LogTemp, Log, TEXT("[페이즈 낙석] %s: 재사용 기둥 %d/%d개 시작"), *GetNameSafe(GetOwner()), Pillars.Num(), Wanted);
	if (Pillars.Num() != Wanted)
	{
		UE_LOG(LogTemp, Warning, TEXT("[페이즈 낙석] 슬롯 태그, 지면 높이, 벽과의 간격을 확인해야 합니다."));
	}
}

void UWHPhaseRockfallComponent::SpawnAttackWave()
{
	if (!bRunning || bEndingPlay || !RoomComponent.IsValid() || !AttackSpawner.IsValid()
		|| RoomComponent->GetRoomState() != EWHRoomStateType::Active) return;
	AttackSpawner->TriggerRockfall(FName(*FString::Printf(TEXT("PhaseAttack_%d"), ++AttackWaveNumber)));
}

void UWHPhaseRockfallComponent::StartFloorTraps()
{
	TArray<UChildActorComponent*> Children;
	GetOwner()->GetComponents<UChildActorComponent>(Children);
	for (UChildActorComponent* Child : Children)
	{
		if (!Child->ComponentHasTag(FloorControllerComponentTag)) continue;
		AWHRandomFloorTrapController* Controller = Cast<AWHRandomFloorTrapController>(Child->GetChildActor());
		if (IsValid(Controller) && !StartedFloorControllers.Contains(Controller))
		{
			StartedFloorControllers.Add(Controller);
			Controller->StartSequence();
		}
	}
	if (StartedFloorControllers.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[페이즈 낙석] %s: PhaseFloorTrap 태그의 바닥 함정 제어기가 없습니다."), *GetNameSafe(GetOwner()));
	}
}

void UWHPhaseRockfallComponent::StopGimmick()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !bRunning) return;
	bRunning = false;
	GetWorld()->GetTimerManager().ClearTimer(AttackTimerHandle);
	if (AttackSpawner.IsValid()) AttackSpawner->StopRockfall();
	for (const TWeakObjectPtr<AWHFallingRock>& Rock : Pillars)
	{
		if (Rock.IsValid()) Rock->StopTrap();
	}
	for (const TWeakObjectPtr<AWHRandomFloorTrapController>& Controller : StartedFloorControllers)
	{
		if (Controller.IsValid()) Controller->StopSequence();
	}
	StartedFloorControllers.Reset();
}
