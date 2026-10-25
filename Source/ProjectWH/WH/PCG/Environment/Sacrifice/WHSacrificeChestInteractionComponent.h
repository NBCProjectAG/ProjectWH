#pragma once
#include "CoreMinimal.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WHSacrificeChestInteractionComponent.generated.h"

/** A single interactable switches from ritual trigger to the normal personal-loot implementation. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHSacrificeChestInteractionComponent : public UWHLootComponent
{
	GENERATED_BODY()
public:
	UWHSacrificeChestInteractionComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
	virtual const FText& GetInteractionText() const override;
};
