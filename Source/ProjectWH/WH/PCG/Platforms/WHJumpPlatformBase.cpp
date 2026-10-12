#include "WHJumpPlatformBase.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/PCG/WHRoomComponent.h"

AWHJumpPlatformBase::AWHJumpPlatformBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(true);

	PlatformMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlatformMesh"));
	PlatformMesh->SetMobility(EComponentMobility::Movable);
	PlatformMesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	PlatformMesh->SetRelativeScale3D(FVector(2.f, 2.f, 0.2f));
	SetRootComponent(PlatformMesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		PlatformMesh->SetStaticMesh(CubeMesh.Object);
	}
}

void AWHJumpPlatformBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHJumpPlatformBase, bActive);
}

void AWHJumpPlatformBase::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		bActive = bStartActive;
		if (bOperateOnlyDuringRoom)
		{
			AActor* RoomActor = GetParentActor();
			UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr;
			if (Room)
			{
				RoomComponent = Room;
				Room->OnRoomStateChanged.AddUObject(this, &AWHJumpPlatformBase::HandleRoomStateChanged);
				bRoomAllowsOperation = Room->GetRoomState() == EWHRoomStateType::Active;
			}
		}
		UpdateOperation();
	}

	ApplyPlatformVisibility();
}

void AWHJumpPlatformBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHJumpPlatformBase::SetPlatformActive(bool bInActive)
{
	if (!HasAuthority() || bActive == bInActive)
	{
		return;
	}

	bActive = bInActive;
	ApplyPlatformVisibility();
	UpdateOperation();
	ForceNetUpdate();
}

void AWHJumpPlatformBase::OnRep_Active()
{
	ApplyPlatformVisibility();
}

void AWHJumpPlatformBase::ApplyPlatformVisibility()
{
	if (!IsValid(PlatformMesh))
	{
		PlatformMesh = FindComponentByClass<UStaticMeshComponent>();
	}
	if (!IsValid(PlatformMesh))
	{
		UE_LOG(LogTemp, Error, TEXT("[WHJumpPlatform] %s has no platform mesh component"), *GetName());
		return;
	}

	const bool bShow = ShouldShowPlatform();
	PlatformMesh->SetHiddenInGame(!bShow);
	PlatformMesh->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void AWHJumpPlatformBase::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room == RoomComponent.Get())
	{
		bRoomAllowsOperation = Room->GetRoomState() == EWHRoomStateType::Active;
		UpdateOperation();
	}
}

void AWHJumpPlatformBase::UpdateOperation()
{
	const bool bShouldOperate = bActive && bRoomAllowsOperation;
	if (bShouldOperate == bOperating)
	{
		return;
	}

	bOperating = bShouldOperate;
	if (bOperating)
	{
		OnOperationStarted();
	}
	else
	{
		OnOperationStopped();
	}
}
