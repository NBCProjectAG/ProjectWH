#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHCartActor.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class USceneComponent;
class UWHCartEscortComponent;
class UWHDefenseTargetComponent;
class UWidgetComponent;
class UNiagaraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** Movable cart actor for the escort encounter. Art can be changed in a Blueprint child. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHCartActor : public AActor
{
	GENERATED_BODY()
public:
	AWHCartActor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostNetReceiveLocationAndRotation() override;
	void RefreshHealthBar();
	void RefreshPushMagicEffect();
	void RefreshLockedChestShield();
	void RefreshDestroyedVisual();
	/** Turns off every BoxComponent (anti-climb blockers in BP_WHCart) once the cart has arrived. */
	void RefreshClimbBlockers();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort") TObjectPtr<UStaticMeshComponent> CartMesh;
	/** Assign a wrecked wagon mesh in BP_WHCart. It replaces the visible cart body on failure, while CartMesh keeps collision. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort|Destroyed") TObjectPtr<UStaticMeshComponent> DestroyedCartVisual;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort") TObjectPtr<UWHCartEscortComponent> Escort;
	/** Makes the cart a priority target for regular monsters while the escort is active. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort") TObjectPtr<UWHDefenseTargetComponent> DefenseTarget;
	/** Screen-facing bar; move this component in BP_WHCart to adjust its height. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort|Health") TObjectPtr<UWidgetComponent> HealthWidget;
	/** Assign a Niagara System in BP_WHCart; it runs only while F is held and the cart is moving. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort|Visual") TObjectPtr<UNiagaraComponent> PushMagicEffect;
	/** Translucent overlay applied to the wagon body and wheel meshes only while pushing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Visual") TObjectPtr<UMaterialInterface> PushEnchantOverlayMaterial;
	/** Move this component in BP_WHCart to position the visible reward chest on the wagon. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort|Reward") TObjectPtr<USceneComponent> RewardChestAnchor;
	/** Shield around the reward chest until the cart arrives; adjust its transform in BP_WHCart. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Escort|Reward") TObjectPtr<UNiagaraComponent> LockedChestShield;
	/** The included SM_WagonWheel02 has a 60 cm radius and its axle runs along local X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Wheels", meta=(ClampMin="1.0", Units="cm")) float WheelRadiusCm = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Wheels") FVector WheelLocalAxis = FVector(1.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Wheels") float WheelRotationSign = 1.f;
	/** Hide the separate intact wheel meshes when DestroyedCartVisual becomes visible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destroyed") bool bHideIntactWheelsWhenDestroyed = true;

private:
	void PlayChestShieldRelease();
	void UpdateChestShieldRelease(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UStaticMesh> ChestShieldReleaseSphere;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ChestShieldReleaseMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ChestShieldReleaseMesh;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ChestShieldReleaseMaterialInstance;
	float ChestShieldReleaseAge = 0.f;
	bool bChestShieldReleasePlayed = false;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> WheelMeshes;
};
