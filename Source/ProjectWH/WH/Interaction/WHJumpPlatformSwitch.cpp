#include "WHJumpPlatformSwitch.h"

#include "WHJumpPlatformSwitchInteractableComponent.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/Platforms/WHJumpPlatformBase.h"
#include "WH/PCG/WHRoomComponent.h"

AWHJumpPlatformSwitch::AWHJumpPlatformSwitch()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->InitBoxExtent(FVector(35.f, 35.f, 50.f));
	InteractionBounds->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	SetRootComponent(InteractionBounds);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(InteractionBounds);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}

	InteractableComponent = CreateDefaultSubobject<UWHJumpPlatformSwitchInteractableComponent>(TEXT("InteractableComponent"));
}

void AWHJumpPlatformSwitch::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHJumpPlatformSwitch, bAvailable);
}

void AWHJumpPlatformSwitch::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}

	AActor* RoomActor = RoomActorOverride ? RoomActorOverride.Get() : GetParentActor();
	UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr;
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHJumpPlatformSwitch] %s has no parent room component"), *GetName());
		return;
	}

	RoomComponent = Room;
	bEnabledByLogic = bEnableWhenRoomStarts;
	Room->OnRoomStateChanged.AddUObject(this, &AWHJumpPlatformSwitch::HandleRoomStateChanged);
	HandleRoomStateChanged(Room);
}

void AWHJumpPlatformSwitch::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ActivationTimerHandle);
	if (HasAuthority())
	{
		DeactivatePlatforms();
	}
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHJumpPlatformSwitch::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get())
	{
		return;
	}

	const bool bRoomActive = Room->GetRoomState() == EWHRoomStateType::Active;
	if (!bRoomActive)
	{
		GetWorldTimerManager().ClearTimer(ActivationTimerHandle);
		DeactivatePlatforms();
	}
	SetAvailable(bRoomActive && bEnabledByLogic && !bUsed && TargetPlatformGroup > 0);
}

void AWHJumpPlatformSwitch::SetSwitchEnabled(bool bEnabled)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (HasAuthority() && Room)
	{
		bEnabledByLogic = bEnabled;
		SetAvailable(bEnabledByLogic && !bUsed && TargetPlatformGroup > 0
			&& Room->GetRoomState() == EWHRoomStateType::Active);
	}
}

void AWHJumpPlatformSwitch::SetAvailable(bool bInAvailable)
{
	if (bAvailable != bInAvailable)
	{
		bAvailable = bInAvailable;
		ForceNetUpdate();
	}
}

void AWHJumpPlatformSwitch::TryUse(APawn* InteractingPawn)
{
	UWHRoomComponent* Room = RoomComponent.Get();
	const AWHCharacter* Character = Cast<AWHCharacter>(InteractingPawn);
	if (!HasAuthority() || !bAvailable || bUsed || !Room || Room->GetRoomState() != EWHRoomStateType::Active
		|| !Character || Character->IsDead() || !Character->GetPlayerState()
		|| !Room->GetPlayersInRoom().Contains(Character->GetPlayerState()))
	{
		return;
	}

	AActor* RoomActor = Room->GetOwner();
	TArray<UChildActorComponent*> ChildActors;
	RoomActor->GetComponents<UChildActorComponent>(ChildActors);
	ActivatedPlatforms.Reset();
	for (UChildActorComponent* ChildComponent : ChildActors)
	{
		AWHJumpPlatformBase* Platform = ChildComponent ? Cast<AWHJumpPlatformBase>(ChildComponent->GetChildActor()) : nullptr;
		if (Platform && Platform->GetPlatformGroup() == TargetPlatformGroup)
		{
			Platform->SetPlatformActive(true);
			ActivatedPlatforms.Add(Platform);
		}
	}

	if (ActivatedPlatforms.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHJumpPlatformSwitch] %s found no platforms in group %d on %s"),
			*GetName(), TargetPlatformGroup, *GetNameSafe(RoomActor));
		return;
	}

	bUsed = true;
	SetAvailable(false);
	GetWorldTimerManager().SetTimer(ActivationTimerHandle, this, &AWHJumpPlatformSwitch::FinishActivation,
		FMath::Max(ActivationDuration, 0.1f), false);
}

void AWHJumpPlatformSwitch::FinishActivation()
{
	DeactivatePlatforms();
	if (bReusableAfterTimeout)
	{
		bUsed = false;
		UWHRoomComponent* Room = RoomComponent.Get();
		SetAvailable(Room && Room->GetRoomState() == EWHRoomStateType::Active
			&& bEnabledByLogic && TargetPlatformGroup > 0);
	}
}

void AWHJumpPlatformSwitch::DeactivatePlatforms()
{
	for (const TWeakObjectPtr<AWHJumpPlatformBase>& Platform : ActivatedPlatforms)
	{
		if (AWHJumpPlatformBase* ValidPlatform = Platform.Get())
		{
			ValidPlatform->SetPlatformActive(false);
		}
	}
	ActivatedPlatforms.Reset();
}
