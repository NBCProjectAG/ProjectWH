#include "Connectors/DungeonPortal.h"
#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"

ADungeonPortal::ADungeonPortal()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	SetRootComponent(TriggerVolume);
	TriggerVolume->SetBoxExtent(FVector(100.f, 100.f, 150.f));
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ADungeonPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyActiveState();
}

void ADungeonPortal::BeginPlay()
{
	Super::BeginPlay();
	ApplyActiveState();
}

void ADungeonPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADungeonPortal, TargetNodeId);
	DOREPLIFETIME(ADungeonPortal, bActive);
}

void ADungeonPortal::SetActive(bool bInActive)
{
	if (HasAuthority() && bActive != bInActive)
	{
		bActive = bInActive;
		OnRep_Active();
	}
}

void ADungeonPortal::OnRep_Active()
{
	ApplyActiveState();
	OnActivationChanged(bActive);
}

void ADungeonPortal::ApplyActiveState()
{
	SetActorHiddenInGame(!bActive);
	TriggerVolume->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}
