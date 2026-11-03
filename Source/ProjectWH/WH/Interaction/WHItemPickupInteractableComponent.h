#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHItemPickupInteractableComponent.generated.h"

/** 바닥에 버린 아이템의 F키 줍기. 줄 수 있는지는 픽업 액터를 따른다. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHItemPickupInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHItemPickupInteractableComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};
