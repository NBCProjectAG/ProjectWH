#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHHealingWellInteractableComponent.generated.h"

class APlayerState;
class UNiagaraSystem;
class USceneComponent;

/** Shared visual state for the well's water surface. Offsets are relative to its BP position. */
USTRUCT()
struct FWHHealingWellWaterState
{
	GENERATED_BODY()

	UPROPERTY()
	float StartOffset = 0.f;

	UPROPERTY()
	float TargetOffset = 0.f;

	UPROPERTY()
	float StartServerTime = 0.f;
};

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
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	/** Fraction of MaxHealth restored on use. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HealRatio = 0.4f;

	/** Played on the player who used the well, including at full health. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|VFX")
	TSoftObjectPtr<UNiagaraSystem> HealingVFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|VFX")
	FVector HealingVFXOffset = FVector::ZeroVector;

	/** Uniform scale applied when the healing effect spawns. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|VFX", meta = (ClampMin = "0.01", UIMin = "0.1", UIMax = "1.0"))
	float HealingVFXScale = 0.4f;

	/** Stops looping effects after this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|VFX", meta = (ClampMin = "0.1"))
	float HealingVFXDuration = 3.f;

	/** Name of the water surface component in BP_HealingWell (currently StaticMesh1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|Water")
	FName WaterSurfaceComponentName = TEXT("StaticMesh1");

	/** Height lost after each player's first use, in centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|Water", meta = (ClampMin = "0.0"))
	float WaterDropPerUse = 25.f;

	/** Maximum total drop from the water surface's original BP position. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|Water", meta = (ClampMin = "0.0"))
	float MaxWaterDrop = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Healing Well|Water", meta = (ClampMin = "0.1"))
	float WaterDropDuration = 2.5f;

private:
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayHealingVFX(APawn* Instigator);

	UFUNCTION()
	void OnRep_WaterState();

	void ResolveWaterSurface();
	void UpdateWaterSurface();
	void StartWaterDrop();
	float GetServerTime() const;
	float GetCurrentWaterOffset() const;

	UPROPERTY(ReplicatedUsing = OnRep_WaterState)
	FWHHealingWellWaterState WaterState;

	TWeakObjectPtr<USceneComponent> WaterSurface;
	FVector InitialWaterRelativeLocation = FVector::ZeroVector;

	/** Replicated so each client hides the prompt after its own use. */
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APlayerState>> UsedPlayers;
};
