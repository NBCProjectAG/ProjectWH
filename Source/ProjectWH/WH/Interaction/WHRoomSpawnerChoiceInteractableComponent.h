#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHRoomSpawnerChoiceInteractableComponent.generated.h"

/** F-key interaction for a room spawner choice. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHRoomSpawnerChoiceInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHRoomSpawnerChoiceInteractableComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};
