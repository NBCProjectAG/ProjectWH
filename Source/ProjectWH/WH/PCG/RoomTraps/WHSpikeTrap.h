#pragma once

#include "CoreMinimal.h"
#include "WHPeriodicAreaTrap.h"
#include "WHSpikeTrap.generated.h"

/** Repeating floor spike. Each occupant is hit at most once during each raised-spike phase. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHSpikeTrap : public AWHPeriodicAreaTrap
{
	GENERATED_BODY()

public:
	AWHSpikeTrap();
};
