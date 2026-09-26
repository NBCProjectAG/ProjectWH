#include "WHElementSelectionAltar.h"
#include "Components/SphereComponent.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Characters/WHCharacter.h"

AWHElementSelectionAltar::AWHElementSelectionAltar()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->InitSphereRadius(150.f);
	TriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	RootComponent = TriggerSphere;
}

void AWHElementSelectionAltar::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		TriggerSphere->OnComponentBeginOverlap.AddDynamic(this, &AWHElementSelectionAltar::OnTriggerBeginOverlap);
	}
}

void AWHElementSelectionAltar::OnTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AWHCharacter* Character = Cast<AWHCharacter>(OtherActor);
	if (!Character || AlreadyPromptedActors.Contains(Character))
	{
		return;
	}

	UWHAugmentComponent* AugmentComponent = Character->GetAugmentComponent();
	if (!AugmentComponent)
	{
		return;
	}

	AlreadyPromptedActors.Add(Character);
	AugmentComponent->PromptStartingElementSelection();
}
