#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHEscortRoute.generated.h"

class USplineComponent;

/** Stationary spline path for a cart. Place and edit spline points in the level. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHEscortRoute : public AActor
{
	GENERATED_BODY()
public:
	AWHEscortRoute();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort") TObjectPtr<USplineComponent> Route;
};
