#include "WHEscortRoute.h"

#include "Components/SplineComponent.h"

AWHEscortRoute::AWHEscortRoute()
{
	PrimaryActorTick.bCanEverTick = false;
	Route = CreateDefaultSubobject<USplineComponent>(TEXT("Route"));
	SetRootComponent(Route);
	Route->bEditableWhenInherited = true;
	// Allow point editing on placed Blueprint instances without first toggling
	// "Override Construction Script" in each instance's details panel.
	Route->bSplineHasBeenEdited = true;
}
