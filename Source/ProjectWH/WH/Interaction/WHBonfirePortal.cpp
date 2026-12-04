#include "WHBonfirePortal.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"

UWHBonfirePortalComponent::UWHBonfirePortalComponent()
{
	InteractionText = NSLOCTEXT("WHBonfire", "PortalVote", "출발 투표");
	bPromptAtBoundsCenter = true;
}

bool UWHBonfirePortalComponent::CanInteract(const APawn* Instigator) const
{
	const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
	const UWHRunStateManagerComponent* Manager = GS ? GS->GetRunStateManagerComponent() : nullptr;
	if (!Instigator || !Manager)
	{
		return false;
	}

	const FWHRunPhaseStateDataStruct& Data = Manager->GetCurrentPhaseStateData();
	return Data.PhaseType == EWHRunPhaseType::Bonfire
		&& Data.Payload.bPortalOpen
		&& !Data.Payload.bVoteInProgress
		&& !Data.Payload.bCollapsing
		&& GS->GetServerWorldTimeSeconds() >= Data.Payload.VoteCooldownEndTimeSeconds;
}

void UWHBonfirePortalComponent::Interact(APawn* Instigator)
{
	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyPortalVoteRequested(Instigator->GetPlayerState());
	}
}

AWHBonfirePortal::AWHBonfirePortal()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;

	InteractionBounds = CreateDefaultSubobject<UCapsuleComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(Mesh);
	InteractionBounds->InitCapsuleSize(100.f, 150.f);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	InteractionBounds->SetGenerateOverlapEvents(true);
	InteractionBounds->SetCanEverAffectNavigation(false);

	PortalComponent = CreateDefaultSubobject<UWHBonfirePortalComponent>(TEXT("PortalComponent"));
}

void AWHBonfirePortal::ApplyInteractionCollision()
{
	if (bUsePassableInteractionBounds)
	{
		// Keep the inherited root as Niagara's attachment anchor, but remove the
		// serialized placeholder Cylinder and its blocking collision.
		Mesh->SetStaticMesh(nullptr);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	else
	{
		InteractionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AWHBonfirePortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyInteractionCollision();
}

void AWHBonfirePortal::BeginPlay()
{
	Super::BeginPlay();
	ApplyInteractionCollision();
}
