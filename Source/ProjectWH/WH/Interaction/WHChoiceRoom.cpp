#include "WHChoiceRoom.h"

#include "WHChoiceRoomComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHChoiceRoomDoorInteractableComponent::UWHChoiceRoomDoorInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHChoiceRoom", "OpenDoor", "문 열기");
}

bool UWHChoiceRoomDoorInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHChoiceRoomDoor* Door = Cast<AWHChoiceRoomDoor>(GetOwner());
	return Instigator && Door && Door->IsAvailable();
}

void UWHChoiceRoomDoorInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHChoiceRoomDoor* Door = Cast<AWHChoiceRoomDoor>(GetOwner()))
	{
		Door->TryOpen(Instigator);
	}
}

AWHChoiceRoomDoor::AWHChoiceRoomDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->InitBoxExtent(FVector(65.f, 25.f, 110.f));
	InteractionBounds->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = InteractionBounds;
	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(InteractionBounds);
	DoorMesh->SetMobility(EComponentMobility::Movable);
	DoorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractableComponent = CreateDefaultSubobject<UWHChoiceRoomDoorInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHChoiceRoomDoor::BeginPlay()
{
	Super::BeginPlay();
	ClosedLocation = DoorMesh->GetRelativeLocation();
	OnRep_Open();
}

void AWHChoiceRoomDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bOpen || !DoorMesh)
	{
		SetActorTickEnabled(false);
		return;
	}

	OpenElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(OpenElapsed / FMath::Max(OpenDuration, 0.01f), 0.f, 1.f);
	DoorMesh->SetRelativeLocation(ClosedLocation + FVector(0.f, 0.f, OpenHeight * Alpha));
	if (Alpha >= 1.f)
	{
		InteractionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetActorTickEnabled(false);
	}
}

void AWHChoiceRoomDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHChoiceRoomDoor, bOpen);
	DOREPLIFETIME(AWHChoiceRoomDoor, bLockedOut);
}

void AWHChoiceRoomDoor::BindRoom(UWHChoiceRoomComponent* InRoom, int32 InSlotIndex)
{
	if (HasAuthority())
	{
		Room = InRoom;
		SlotIndex = InSlotIndex;
	}
}

void AWHChoiceRoomDoor::TryOpen(APawn* InteractingPawn)
{
	if (HasAuthority() && IsValid(InteractingPawn) && IsAvailable() && Room.IsValid())
	{
		Room->OpenRoom(SlotIndex);
	}
}

void AWHChoiceRoomDoor::SetLockedOut(bool bInLockedOut)
{
	if (HasAuthority() && bLockedOut != bInLockedOut)
	{
		bLockedOut = bInLockedOut;
		ForceNetUpdate();
	}
}
void AWHChoiceRoomDoor::OpenDoor()
{
	if (HasAuthority() && !bOpen)
	{
		bOpen = true;
		OnRep_Open();
		ForceNetUpdate();
	}
}

void AWHChoiceRoomDoor::OnRep_Open()
{
	if (!DoorMesh || !InteractionBounds)
	{
		return;
	}
	OpenElapsed = 0.f;
	if (bOpen)
	{
		SetActorTickEnabled(true);
	}
	else
	{
		DoorMesh->SetRelativeLocation(ClosedLocation);
		InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		SetActorTickEnabled(false);
	}
}

UWHChoiceRoomButtonInteractableComponent::UWHChoiceRoomButtonInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHChoiceRoom", "ClearButton", "클리어 포탈 열기");
}

bool UWHChoiceRoomButtonInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHChoiceRoomButton* Button = Cast<AWHChoiceRoomButton>(GetOwner());
	return Instigator && Button && !Button->IsUsed();
}

void UWHChoiceRoomButtonInteractableComponent::Interact(APawn* Instigator)
{
	if (AWHChoiceRoomButton* Button = Cast<AWHChoiceRoomButton>(GetOwner()))
	{
		Button->TryUse(Instigator);
	}
}

AWHChoiceRoomButton::AWHChoiceRoomButton()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->InitBoxExtent(FVector(35.f, 35.f, 50.f));
	InteractionBounds->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = InteractionBounds;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(InteractionBounds);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
		Mesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.f));
	}
	InteractableComponent = CreateDefaultSubobject<UWHChoiceRoomButtonInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHChoiceRoomButton::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHChoiceRoomButton, bUsed);
}

void AWHChoiceRoomButton::BindRoom(UWHChoiceRoomComponent* InRoom, int32 InSlotIndex)
{
	if (HasAuthority())
	{
		Room = InRoom;
		SlotIndex = InSlotIndex;
	}
}

void AWHChoiceRoomButton::TryUse(APawn* InteractingPawn)
{
	if (HasAuthority() && IsValid(InteractingPawn) && !bUsed && Room.IsValid()
		&& Room->CompleteRoom(SlotIndex))
	{
		bUsed = true;
		ForceNetUpdate();
	}
}
