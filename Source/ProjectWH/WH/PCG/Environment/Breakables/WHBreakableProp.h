#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "WHBreakableProp.generated.h"

class AWHBreakableProp;
class UAbilitySystemComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWHBreakableComponent;
class UWHCharacterAttributeSet;
struct FActiveGameplayEffectsContainer;
struct FGameplayEffectSpec;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHBreakablePropBroken, AWHBreakableProp*, Prop);

/** Stationary scenery. Pawn ancestry supports the existing player area-attack search. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHBreakableProp : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHBreakableProp();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Breakable")
	TObjectPtr<UStaticMeshComponent> PropMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Breakable")
	TObjectPtr<UWHBreakableComponent> Breakable;

	/** Set meshes on a child BP; the reusable class does not select any room assets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Breakable")
	TObjectPtr<UStaticMesh> IntactMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Breakable")
	TObjectPtr<UStaticMesh> RuinedMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Breakable", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "WH|Breakable")
	float CurrentHealth = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Broken, BlueprintReadOnly, Category = "WH|Breakable")
	bool bBroken = false;

	/** Server event for optional room wiring. The ruined prop remains in place. */
	UPROPERTY(BlueprintAssignable, Category = "WH|Breakable")
	FWHBreakablePropBroken OnBroken;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Breakable")
	TObjectPtr<UAbilitySystemComponent> PropAbilitySystem;

	UPROPERTY()
	TObjectPtr<UWHCharacterAttributeSet> PropAttributes;

private:
	bool CanApplyEffect(const FActiveGameplayEffectsContainer& Container, const FGameplayEffectSpec& Spec) const;
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void FinishBreak();
	void ApplyAppearance();

	UFUNCTION()
	void OnRep_Broken();

	bool bBreakQueued = false;
	FTimerHandle BreakTimer;
};
