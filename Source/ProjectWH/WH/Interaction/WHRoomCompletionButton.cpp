#include "WHRoomCompletionButton.h"
#include "WHRoomCompletionInteractableComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/WHRoomComponent.h"

AWHRoomCompletionButton::AWHRoomCompletionButton()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 상호작용 탐색이 WorldDynamic 충돌체를 찾는다. Mesh가 없어도 버튼을 선택할 수 있다.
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

	InteractableComponent = CreateDefaultSubobject<UWHRoomCompletionInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHRoomCompletionButton::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRoomCompletionButton, CompletionResult);
	DOREPLIFETIME(AWHRoomCompletionButton, bAvailable);
}

void AWHRoomCompletionButton::BeginPlay()
{
	Super::BeginPlay();
	OnRep_CompletionResult();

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
		UE_LOG(LogTemp, Error, TEXT("[WHRoomButton] %s has no parent room component"), *GetName());
		return;
	}

	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &AWHRoomCompletionButton::HandleRoomStateChanged);
	Room->OnRoomSpawnerGroupSelected.AddUObject(this, &AWHRoomCompletionButton::HandleSpawnerGroupSelected);
	HandleRoomStateChanged(Room);
	if (bDisableWhenSpawnerGroupSelected && Room->GetSelectedSpawnerNumber() > 0)
	{
		SetButtonEnabled(false);
	}
}

void AWHRoomCompletionButton::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRoomCompletionButton::OnRep_CompletionResult()
{
	// BP에 저장된 컴포넌트 참조가 비어 있어도 실제 네이티브 컴포넌트가 남아 있을 수 있다.
	if (!IsValid(InteractableComponent))
	{
		InteractableComponent = FindComponentByClass<UWHRoomCompletionInteractableComponent>();
	}
	if (!IsValid(InteractableComponent))
	{
		UE_LOG(LogTemp, Error, TEXT("[WHRoomButton] %s has no completion interactable component"), *GetName());
		return;
	}

	InteractableComponent->UpdateInteractionText(CompletionResult);
}

void AWHRoomCompletionButton::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	SetAvailable(Room == RoomComponent.Get() && Room->GetRoomState() == EWHRoomStateType::Active
		&& bEnableWhenRoomStarts
		&& CompletionResult != EWHRoomCompletionResultType::None);
}

void AWHRoomCompletionButton::HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 /*SelectedNumber*/)
{
	if (bDisableWhenSpawnerGroupSelected && Room == RoomComponent.Get())
	{
		SetButtonEnabled(false);
	}
}

void AWHRoomCompletionButton::SetButtonEnabled(bool bEnabled)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (!HasAuthority() || !Room)
	{
		return;
	}
	SetAvailable(bEnabled && Room->GetRoomState() == EWHRoomStateType::Active
		&& CompletionResult != EWHRoomCompletionResultType::None);
}

void AWHRoomCompletionButton::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
	}
}

void AWHRoomCompletionButton::TryUse(APawn* InteractingPawn)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	const AWHCharacter* Character = Cast<AWHCharacter>(InteractingPawn);
	if (!HasAuthority() || !bAvailable || !Room || Room->GetRoomState() != EWHRoomStateType::Active
		|| !Character || Character->IsDead() || !Character->GetPlayerState()
		|| !Room->GetPlayersInRoom().Contains(Character->GetPlayerState()))
	{
		return;
	}

	SetAvailable(false);
	Room->CompleteRoom(CompletionResult);
}
