#include "Connectors/DungeonDoor.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"

ADungeonDoor::ADungeonDoor()
{
	PrimaryActorTick.bCanEverTick = false;

	// Spawned by the server's generator at runtime, so it must replicate; always relevant so it never
	// disappears on a client just because the player is far away.
	bReplicates = true;
	bAlwaysRelevant = true;

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(SceneRoot);

	// The generator places the door ConnectorOffset (250) above the floor; the box reaches the floor and
	// 250 into both rooms.
	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	TriggerVolume->SetupAttachment(SceneRoot);
	TriggerVolume->SetBoxExtent(FVector(200.f, 250.f, 250.f));
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ADungeonDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADungeonDoor, bIsOpen);
	DOREPLIFETIME(ADungeonDoor, bChildActorEffectsEnabled);
}

void ADungeonDoor::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Before BeginPlay: a client can receive bIsOpen (OnRep) before its BeginPlay runs.
	ClosedLocation = DoorMesh->GetRelativeLocation();
}

void ADungeonDoor::BeginPlay()
{
	Super::BeginPlay();
	ApplyChildActorEffects();
	GetWorldTimerManager().SetTimerForNextTick(this, &ADungeonDoor::ApplyChildActorEffects);
}

void ADungeonDoor::SetOpen(bool bOpen)
{
	if (!HasAuthority() || bIsOpen == bOpen)
	{
		return;
	}

	bIsOpen = bOpen;
	OnRep_IsOpen();
}

void ADungeonDoor::SetChildActorEffectsEnabled(bool bEnabled)
{
	if (!HasAuthority() || bChildActorEffectsEnabled == bEnabled)
	{
		return;
	}

	bChildActorEffectsEnabled = bEnabled;
	OnRep_ChildActorEffectsEnabled();
	ForceNetUpdate();
}

void ADungeonDoor::OnRep_IsOpen()
{
	StartMove();

	USoundBase* Sound = bIsOpen ? OpenSound : CloseSound;
	if (Sound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
	}

	OnOpenChanged(bIsOpen);
}

void ADungeonDoor::OnRep_ChildActorEffectsEnabled()
{
	ApplyChildActorEffects();
	GetWorldTimerManager().SetTimerForNextTick(this, &ADungeonDoor::ApplyChildActorEffects);
}

void ADungeonDoor::ApplyChildActorEffects()
{
	// Child actor lights and fire effects follow the replicated room-clear signal.
	TArray<AActor*> ChildActors;
	GetAllChildActors(ChildActors, true);
	for (AActor* ChildActor : ChildActors)
	{
		if (!IsValid(ChildActor))
		{
			continue;
		}

		TArray<ULightComponent*> Lights;
		ChildActor->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* Light : Lights)
		{
			if (IsValid(Light))
			{
				Light->SetVisibility(bChildActorEffectsEnabled);
			}
		}

		TArray<UFXSystemComponent*> Effects;
		ChildActor->GetComponents<UFXSystemComponent>(Effects);
		for (UFXSystemComponent* Effect : Effects)
		{
			if (IsValid(Effect))
			{
				Effect->SetVisibility(bChildActorEffectsEnabled);
			}
		}
	}
}

void ADungeonDoor::StartMove()
{
	MoveStartLocation = DoorMesh->GetRelativeLocation();
	MoveTargetLocation = bIsOpen ? ClosedLocation + OpenOffset : ClosedLocation;
	MoveElapsed = 0.f;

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
