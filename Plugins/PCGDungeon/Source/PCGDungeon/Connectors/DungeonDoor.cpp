#include "Connectors/DungeonDoor.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"

ADungeonDoor::ADungeonDoor()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(SceneRoot);

	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	TriggerVolume->SetupAttachment(SceneRoot);
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ADungeonDoor::BeginPlay()
{
	Super::BeginPlay();

	ClosedLocation = DoorMesh->GetRelativeLocation();

	TriggerVolume->OnComponentBeginOverlap.AddDynamic(this, &ADungeonDoor::OnTriggerBeginOverlap);
	TriggerVolume->OnComponentEndOverlap.AddDynamic(this, &ADungeonDoor::OnTriggerEndOverlap);
}

void ADungeonDoor::OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (OtherActor && OtherActor->ActorHasTag("Player") && !bIsOpen)
	{
		OpenDoor();
	}
}

void ADungeonDoor::OnTriggerEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (OtherActor && OtherActor->ActorHasTag("Player") && bIsOpen)
	{
		CloseDoor();
	}
}

void ADungeonDoor::OpenDoor()
{
	bIsOpen = true;
	MoveStartLocation = DoorMesh->GetRelativeLocation();
	MoveTargetLocation = ClosedLocation + OpenOffset;
	MoveElapsed = 0.f;

	if (OpenSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, OpenSound, GetActorLocation());
	}

	GetWorldTimerManager().SetTimer(MoveTimerHandle, this, &ADungeonDoor::TickMove, 0.01f, true);
}

void ADungeonDoor::CloseDoor()
{
	bIsOpen = false;
	MoveStartLocation = DoorMesh->GetRelativeLocation();
	MoveTargetLocation = ClosedLocation;
	MoveElapsed = 0.f;

	if (CloseSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, CloseSound, GetActorLocation());
	}

	GetWorldTimerManager().SetTimer(MoveTimerHandle, this, &ADungeonDoor::TickMove, 0.01f, true);
}

void ADungeonDoor::TickMove()
{
	MoveElapsed += 0.01f;
	// ClampMin on MoveDuration only guards the editor UI, not a value set via C++/Blueprint — guard
	// the actual division too.
	const float Alpha = FMath::Clamp(MoveElapsed / FMath::Max(MoveDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const float EasedAlpha = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.0f);

	DoorMesh->SetRelativeLocation(FMath::Lerp(MoveStartLocation, MoveTargetLocation, EasedAlpha));

	if (Alpha >= 1.f)
	{
		DoorMesh->SetRelativeLocation(MoveTargetLocation);
		GetWorldTimerManager().ClearTimer(MoveTimerHandle);
	}
}
