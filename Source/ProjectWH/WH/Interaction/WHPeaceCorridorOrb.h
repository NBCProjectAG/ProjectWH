#pragma once

#include "CoreMinimal.h"
#include "WHHealingWellInteractableComponent.h"
#include "GameFramework/Actor.h"
#include "WHPeaceCorridorOrb.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;

/** A single-use healing pickup attached to the existing orb in the peace corridor room. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPeaceCorridorOrbInteractableComponent : public UWHHealingWellInteractableComponent
{
	GENERATED_BODY()

public:
	UWHPeaceCorridorOrbInteractableComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_Consumed();

	void HideOrb() const;

	UPROPERTY(ReplicatedUsing = OnRep_Consumed)
	bool bConsumed = false;
};

/** One actor owns the pedestal, light, healing orb, and interaction probe. */
UCLASS()
class PROJECTWH_API AWHPeaceCorridorOrb : public AActor
{
	GENERATED_BODY()

public:
	AWHPeaceCorridorOrb();
	void HideOrb();

private:
	UPROPERTY(VisibleAnywhere, Category = "WH|Interaction")
	TObjectPtr<USphereComponent> InteractionProbe;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> Fire;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> Orb;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPointLightComponent> PointLight;

	UPROPERTY(VisibleAnywhere, Category = "WH|Interaction")
	TObjectPtr<UWHPeaceCorridorOrbInteractableComponent> Interactable;
};
