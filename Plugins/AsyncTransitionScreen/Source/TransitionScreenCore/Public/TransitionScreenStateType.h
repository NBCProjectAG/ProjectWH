#pragma once

#include "CoreMinimal.h"
#include "TransitionScreenStateType.generated.h"

UENUM(BlueprintType)
enum class ETransitionScreenStateType : uint8
{
	Idle,
	WaitingPreload,       // Waiting for assets + level to finish loading
	WaitingController,    // Waiting for the local player controller to spawn (guards against replication delay)
	WaitingWarmup,        // Waiting for a short render warmup
	WaitingHideDelay,      // Holding the screen up to guarantee a minimum display duration
	Hidden
};
