#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHRelicOrbInteractableComponent.generated.h"

/** 필드 유물 오브의 F키 줍기. 줄 수 있는지는 오브 액터(주인, 이미 주웠는지)를 따른다. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHRelicOrbInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHRelicOrbInteractableComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};
