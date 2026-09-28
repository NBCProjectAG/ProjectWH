#include "WHBonfirePortal.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"

UWHBonfirePortalComponent::UWHBonfirePortalComponent()
{
	InteractionText = NSLOCTEXT("WHBonfire", "PortalVote", "출발 투표");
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

	PortalComponent = CreateDefaultSubobject<UWHBonfirePortalComponent>(TEXT("PortalComponent"));
}
