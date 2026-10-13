#include "WHRoomTimedCombatStarter.h"

#include "WHRoomTimedCombatStarterInteractableComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/WHRoomComponent.h"

AWHRoomTimedCombatStarter::AWHRoomTimedCombatStarter()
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

	InteractableComponent = CreateDefaultSubobject<UWHRoomTimedCombatStarterInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHRoomTimedCombatStarter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRoomTimedCombatStarter, bAvailable);
}

void AWHRoomTimedCombatStarter::BeginPlay()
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
		UE_LOG(LogTemp, Error, TEXT("[WHRoomTimedCombatStarter] %s has no parent room component"), *GetName());
		return;
	}

	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &AWHRoomTimedCombatStarter::HandleRoomStateChanged);
	Room->OnRoomTimedCombatStartRequested.AddUObject(this, &AWHRoomTimedCombatStarter::HandleStartRequested);
	HandleRoomStateChanged(Room);
}

void AWHRoomTimedCombatStarter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomTimedCombatStartRequested.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRoomTimedCombatStarter::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	SetAvailable(Room && Room == RoomComponent.Get() && bEnableWhenRoomStarts && Room->CanStartTimedCombat());
}

void AWHRoomTimedCombatStarter::HandleStartRequested(UWHRoomComponent* Room)
{
	if (Room == RoomComponent.Get())
	{
		SetAvailable(false);
	}
}

void AWHRoomTimedCombatStarter::SetStarterEnabled(bool bEnabled)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (HasAuthority() && Room)
	{
		SetAvailable(bEnabled && Room->CanStartTimedCombat());
	}
}

void AWHRoomTimedCombatStarter::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
	}
}

void AWHRoomTimedCombatStarter::TryUse(APawn* InteractingPawn)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	const AWHCharacter* Character = Cast<AWHCharacter>(InteractingPawn);
	if (!HasAuthority() || !bAvailable || !Room || Room->GetRoomState() != EWHRoomStateType::Active
		|| !Character || Character->IsDead() || !Character->GetPlayerState()
		|| !Room->GetPlayersInRoom().Contains(Character->GetPlayerState()))
	{
		return;
	}

	if (Room->TryStartTimedCombat())
	{
		SetAvailable(false);
	}
}
