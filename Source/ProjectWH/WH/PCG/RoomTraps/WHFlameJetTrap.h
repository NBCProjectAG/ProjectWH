#pragma once

#include "CoreMinimal.h"
#include "WHPeriodicAreaTrap.h"
#include "WHFlameJetTrap.generated.h"

class UArrowComponent;
class USceneComponent;

/** Fires a single flame lane forward from the actor's origin along local +X. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHFlameJetTrap : public AWHPeriodicAreaTrap
{
	GENERATED_BODY()

public:
	AWHFlameJetTrap();
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	/** Place the actor at the nozzle or wall; local +X points into the room. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Flame")
	TObjectPtr<USceneComponent> FlameOrigin;

	/** Attach the flame visual here. The damage lane starts at this arrow. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap|Flame")
	TObjectPtr<UArrowComponent> FlameMuzzle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Flame|Area", meta = (ClampMin = "1.0"))
	float FlameLength = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Flame|Area", meta = (ClampMin = "1.0"))
	float FlameHalfWidth = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Flame|Area", meta = (ClampMin = "1.0"))
	float FlameHalfHeight = 100.f;
};
