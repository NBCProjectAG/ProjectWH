#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHRoomTimedCombatStarterInteractableComponent.generated.h"

/** F-key interaction for a Timed Combat start object. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHRoomTimedCombatStarterInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHRoomTimedCombatStarterInteractableComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};
