#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHJumpPlatformSwitchInteractableComponent.generated.h"

/** F-key interaction for revealing a jump platform group. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHJumpPlatformSwitchInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHJumpPlatformSwitchInteractableComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};
