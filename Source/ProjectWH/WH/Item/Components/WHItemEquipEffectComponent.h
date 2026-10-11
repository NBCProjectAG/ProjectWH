//WHItemEquipEffectComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GridInventoryTypes.h"
#include "WHItemEquipEffectComponent.generated.h"

class UAbilitySystemComponent;
class UGridInventoryComponent;
class UWHItemInstanceStatsComponent;
struct FOnAttributeChangeData;

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHItemEquipEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHItemEquipEffectComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FWHEquipmentTwoStatRuntimeTest;
	static float GetEquipmentEffectMagnitude(FGameplayTag StatTag, float DisplayValue);
	TWeakObjectPtr<UAbilitySystemComponent> MoveSpeedASC;
	FDelegateHandle MoveSpeedChangedHandle;
	void BindMoveSpeed(UAbilitySystemComponent* ASC);
	void UpdateMoveSpeed();
	void OnMoveSpeedChanged(const FOnAttributeChangeData& Data);
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> Inventory;
	
	UPROPERTY(Transient)
	TObjectPtr<UWHItemInstanceStatsComponent> InstanceStats;

	TMap<FGuid, TArray<FActiveGameplayEffectHandle>> ActiveEffectsByInstance;

	UFUNCTION()
	void RefreshEquippedEffects();

	UAbilitySystemComponent* GetOwnerAbilitySystem() const;
	void ApplyEffectsForEquippedSlot(
		const FGridInventorySlot& Slot,
		UAbilitySystemComponent* ASC);

	void RemoveEffectsForInstance(const FGuid& InstanceId);
	void RemoveAllEquipmentEffects();
};
