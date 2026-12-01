#include "WHRoomSpawnerChoice.h"

#include "WHRoomSpawnerChoiceInteractableComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/WHRoomComponent.h"

AWHRoomSpawnerChoice::AWHRoomSpawnerChoice()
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
	Mesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}

	InteractableComponent = CreateDefaultSubobject<UWHRoomSpawnerChoiceInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHRoomSpawnerChoice::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRoomSpawnerChoice, SpawnerNumber);
	DOREPLIFETIME(AWHRoomSpawnerChoice, bAvailable);
}

void AWHRoomSpawnerChoice::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}

	AActor* RoomActor = RoomActorOverride ? RoomActorOverride.Get() : GetParentActor();
	if (!RoomActor)
	{
		RoomActor = GetOwner();
	}
	UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr;
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHRoomChoice] %s has no parent room component"), *GetName());
		return;
	}

	RoomComponent = Room;
	Room->RegisterSpawnerChoice(this);
	Room->OnRoomStateChanged.AddUObject(this, &AWHRoomSpawnerChoice::HandleRoomStateChanged);
	Room->OnRoomSpawnerGroupSelected.AddUObject(this, &AWHRoomSpawnerChoice::HandleGroupSelected);
	HandleRoomStateChanged(Room);
}

void AWHRoomSpawnerChoice::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRoomSpawnerChoice::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	SetAvailable(Room == RoomComponent.Get() && Room->GetRoomState() == EWHRoomStateType::Active
		&& Room->GetSelectedSpawnerNumber() == 0 && bEnableWhenRoomStarts && SpawnerNumber > 0);
}

void AWHRoomSpawnerChoice::HandleGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber)
{
	if (Room == RoomComponent.Get())
	{
		SetAvailable(false);
	}
}

void AWHRoomSpawnerChoice::SetChoiceEnabled(bool bEnabled)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (HasAuthority() && Room)
	{
		SetAvailable(bEnabled && Room->GetRoomState() == EWHRoomStateType::Active
			&& Room->GetSelectedSpawnerNumber() == 0 && SpawnerNumber > 0);
	}
}

void AWHRoomSpawnerChoice::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
	}
}

void AWHRoomSpawnerChoice::TryUse(APawn* InteractingPawn)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	const AWHCharacter* Character = Cast<AWHCharacter>(InteractingPawn);
	if (!HasAuthority() || !bAvailable || !Room || Room->GetRoomState() != EWHRoomStateType::Active
		|| !Character || Character->IsDead() || !Character->GetPlayerState()
		|| !Room->GetPlayersInRoom().Contains(Character->GetPlayerState()))
	{
		return;
	}

	if (Room->TrySelectSpawnerGroup(SpawnerNumber, GetSpawnerStartDelay()))
	{
		Room->SetCompletionButtonsEnabled(EWHRoomCompletionResultType::GiveUp, false);
		OnChoiceUsed();
	}
}
