#include "WHVerticalSlidingDoor.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "WH/Characters/WHCharacter.h"

AWHVerticalSlidingDoor::AWHVerticalSlidingDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(SceneRoot);
	DoorMesh->SetMobility(EComponentMobility::Movable);
	DoorMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(SceneRoot);
	Trigger->InitBoxExtent(FVector(200.f, 200.f, 150.f));
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->SetCanEverAffectNavigation(false);
	Trigger->SetHiddenInGame(true);
}

void AWHVerticalSlidingDoor::BeginPlay()
{
	Super::BeginPlay();
	ClosedLocation = DoorMesh->GetRelativeLocation();
	if (Motion.StartTime < 0.f)
	{
		Motion.bOpen = bInitiallyOpen;
	}
	UpdateDoorPosition();

	if (HasAuthority())
	{
		Trigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleTriggerBeginOverlap);
		GetWorld()->GetTimerManager().SetTimer(InitialOverlapCheckTimer, this,
			&ThisClass::CheckCurrentOverlaps, 0.2f, true);
	}
}

void AWHVerticalSlidingDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Trigger->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleTriggerBeginOverlap);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(InitialOverlapCheckTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHVerticalSlidingDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Motion);
}

float AWHVerticalSlidingDoor::GetSynchronizedTime() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds()
		: (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
}

float AWHVerticalSlidingDoor::GetOpenFraction() const
{
	if (Motion.StartTime < 0.f)
	{
		return Motion.bOpen ? 1.f : 0.f;
	}

	const float Progress = FMath::Clamp(
		(GetSynchronizedTime() - Motion.StartTime) / FMath::Max(MoveDuration, 0.01f), 0.f, 1.f);
	const float EasedProgress = Progress * Progress * (3.f - 2.f * Progress);
	return FMath::Lerp(Motion.StartFraction, Motion.bOpen ? 1.f : 0.f, EasedProgress);
}

void AWHVerticalSlidingDoor::UpdateDoorPosition()
{
	if (!DoorMesh)
	{
		return;
	}

	const float Direction = OpenDirection == EWHVerticalDoorDirection::Up ? 1.f : -1.f;
	DoorMesh->SetRelativeLocation(ClosedLocation + FVector::UpVector * Direction * MoveDistance * GetOpenFraction());

	const bool bMoving = Motion.StartTime >= 0.f
		&& GetSynchronizedTime() - Motion.StartTime < FMath::Max(MoveDuration, 0.01f);
	SetActorTickEnabled(bMoving);
}

void AWHVerticalSlidingDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateDoorPosition();
}

void AWHVerticalSlidingDoor::SetDoorOpen(bool bNewOpen)
{
	if (!HasAuthority() || Motion.bOpen == bNewOpen)
	{
		return;
	}

	Motion.StartFraction = GetOpenFraction();
	Motion.bOpen = bNewOpen;
	Motion.StartTime = GetSynchronizedTime();
	UpdateDoorPosition();
	ForceNetUpdate();
}

void AWHVerticalSlidingDoor::OpenDoor()
{
	SetDoorOpen(true);
}

void AWHVerticalSlidingDoor::CloseDoor()
{
	SetDoorOpen(false);
}

void AWHVerticalSlidingDoor::ToggleDoor()
{
	SetDoorOpen(!Motion.bOpen);
}

void AWHVerticalSlidingDoor::OnRep_Motion()
{
	if (HasActorBegunPlay())
	{
		UpdateDoorPosition();
	}
}

void AWHVerticalSlidingDoor::HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	const FHitResult& SweepResult)
{
	const AWHCharacter* Player = Cast<AWHCharacter>(OtherActor);
	if (!Player || !Player->IsPlayerControlled() || Player->IsDead()
		|| OtherComp != Player->GetCapsuleComponent() || (bHasTriggered && !bToggleOnReentry))
	{
		return;
	}

	bHasTriggered = true;
	GetWorld()->GetTimerManager().ClearTimer(InitialOverlapCheckTimer);
	ToggleDoor();
}

void AWHVerticalSlidingDoor::CheckCurrentOverlaps()
{
	if (bHasTriggered)
	{
		GetWorld()->GetTimerManager().ClearTimer(InitialOverlapCheckTimer);
		return;
	}

	TArray<UPrimitiveComponent*> Components;
	Trigger->GetOverlappingComponents(Components);
	for (UPrimitiveComponent* Component : Components)
	{
		AWHCharacter* Player = Component ? Cast<AWHCharacter>(Component->GetOwner()) : nullptr;
		if (Player && Player->IsPlayerControlled() && !Player->IsDead()
			&& Component == Player->GetCapsuleComponent())
		{
			bHasTriggered = true;
			GetWorld()->GetTimerManager().ClearTimer(InitialOverlapCheckTimer);
			ToggleDoor();
			return;
		}
	}
}
