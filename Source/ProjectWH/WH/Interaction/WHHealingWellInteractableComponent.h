#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHHealingWellInteractableComponent.generated.h"

class APlayerState;

/** Attach to a replicated well actor. Each player can use it once, even at full health. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHHealingWellInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHHealingWellInteractableComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;

protected:
	/** Fraction of MaxHealth restored on use. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HealRatio = 0.4f;

private:
	/** Replicated so each client hides the prompt after its own use. */
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APlayerState>> UsedPlayers;
};
