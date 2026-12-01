#include "WHChoiceRoom.h"

#include "WHChoiceRoomComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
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
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCanEverAffectNavigation(false);
	RootComponent = InteractionBounds;
	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(InteractionBounds);
	DoorMesh->SetMobility(EComponentMobility::Movable);
	DoorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DoorBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("DoorBlocker"));
	DoorBlocker->SetupAttachment(DoorMesh);
	DoorBlocker->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	DoorBlocker->SetGenerateOverlapEvents(false);
	InteractableComponent = CreateDefaultSubobject<UWHChoiceRoomDoorInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHChoiceRoomDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FitDoorBlocker();
}

void AWHChoiceRoomDoor::BeginPlay()
{
	Super::BeginPlay();
	FitDoorBlocker();
	ClosedLocation = DoorMesh->GetRelativeLocation();
	OnRep_Open();
}

void AWHChoiceRoomDoor::FitDoorBlocker()
{
	const FVector FallbackExtent = InteractionBounds->GetUnscaledBoxExtent();
	FVector Min = -FallbackExtent;
	FVector Max = FallbackExtent;
	if (DoorMesh->GetStaticMesh())
	{
		DoorMesh->GetLocalBounds(Min, Max);
	}
	DoorBlocker->SetBoxExtent((Max - Min) * 0.5);
	DoorBlocker->SetRelativeLocation((Min + Max) * 0.5);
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
	if (!DoorMesh)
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
	return Instigator && Button && Button->IsAvailable();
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
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(RootComponent);
	InteractionBounds->InitBoxExtent(FVector(35.f, 35.f, 50.f));
	InteractionBounds->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
		Mesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.f));
	}
	HandleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandleMesh"));
	HandleMesh->SetupAttachment(RootComponent);
	HandleMesh->SetMobility(EComponentMobility::Movable);
	HandleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractableComponent = CreateDefaultSubobject<UWHChoiceRoomButtonInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHChoiceRoomButton::BeginPlay()
{
	Super::BeginPlay();
	RestHandleRotation = HandleMesh->GetRelativeRotation().Quaternion();
	OnRep_PullStartTime();
}

void AWHChoiceRoomButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Elapsed = GetSynchronizedTime() - PullStartTime;
	const float Alpha = FMath::Clamp(static_cast<float>(Elapsed) / FMath::Max(PullDuration, 0.01f), 0.f, 1.f);
	const FQuat PulledRotation = RestHandleRotation * HandlePullRotation.Quaternion();
	HandleMesh->SetRelativeRotation(FQuat::Slerp(RestHandleRotation, PulledRotation,
		FMath::SmoothStep(0.f, 1.f, Alpha)));
	if (Alpha >= 1.f)
	{
		SetActorTickEnabled(false);
		if (HasAuthority())
		{
			FinishUse();
		}
	}
}

void AWHChoiceRoomButton::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHChoiceRoomButton, bUsed);
	DOREPLIFETIME(AWHChoiceRoomButton, PullStartTime);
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
	if (!HasAuthority() || !IsValid(InteractingPawn) || !IsAvailable() || !Room.IsValid()
		|| !Room->CanCompleteRoom(SlotIndex))
	{
		return;
	}
	if (!HandleMesh->GetStaticMesh())
	{
		FinishUse();
		return;
	}
	PullStartTime = GetSynchronizedTime();
	OnRep_PullStartTime();
	ForceNetUpdate();
}

void AWHChoiceRoomButton::FinishUse()
{
	if (Room.IsValid() && Room->CompleteRoom(SlotIndex))
	{
		bUsed = true;
	}
	else
	{
		PullStartTime = -1.0;
		OnRep_PullStartTime();
	}
	ForceNetUpdate();
}

void AWHChoiceRoomButton::OnRep_PullStartTime()
{
	if (PullStartTime < 0.0 && HasActorBegunPlay())
	{
		HandleMesh->SetRelativeRotation(RestHandleRotation);
	}
	SetActorTickEnabled(PullStartTime >= 0.0);
}

double AWHChoiceRoomButton::GetSynchronizedTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}
