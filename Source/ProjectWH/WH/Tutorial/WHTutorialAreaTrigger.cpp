#include "WHTutorialAreaTrigger.h"
#include "Components/BoxComponent.h"
#include "WHTutorialGameMode.h"
#include "WH/Characters/WHCharacter.h"

AWHTutorialAreaTrigger::AWHTutorialAreaTrigger()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(400.0, 400.0, 200.0));
	Box->SetCollisionProfileName(TEXT("Trigger"));
	RootComponent = Box;
}

void AWHTutorialAreaTrigger::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);

	if (!HasAuthority() || !Cast<AWHCharacter>(OtherActor))
	{
		return;
	}
	if (AWHTutorialGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		GameMode->ReportObjective(EWHTutorialObjectiveType::ApproachArea);
	}
}
