#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GridEquipmentEffectBridge.generated.h"

class UGridInventoryComponent;
class UAbilitySystemComponent;
class UGameplayEffect;
struct FActiveGameplayEffect;

/** Plugin GAS adapter: add beside Inventory and bind your initialized ASC. */
UCLASS(Blueprintable, ClassGroup=(Inventory), meta=(BlueprintSpawnableComponent))
class GRIDINVENTORYGAS_API UGridEquipmentEffectBridge : public UActorComponent
{
    GENERATED_BODY()
public:
    UGridEquipmentEffectBridge();
    /** Opt in to finding an ASC on the owner or its PlayerState Pawn. Does not initialize ActorInfo or attributes. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment")
    bool bAutoBindAbilitySystem = false;
    UPROPERTY(EditDefaultsOnly, Category="Equipment")
    TMap<FName, TSubclassOf<UGameplayEffect>> EquipmentEffects;

    /** Safe before/after BeginPlay. Pass nullptr on unpossession. Rebinding the same ASC is idempotent. */
    UFUNCTION(BlueprintCallable, Category="Equipment")
    void BindAbilitySystemComponent(UAbilitySystemComponent* NewASC);
    /** Detach only if the departing Pawn still owns the bound ASC (protects possession ordering). */
    UFUNCTION(BlueprintCallable, Category="Equipment")
    void UnbindAbilitySystemComponent(UAbilitySystemComponent* DepartingASC);
    /** A game may suppress equipment effects during death, then enable after initializing respawn attributes. */
    UFUNCTION(BlueprintCallable, Category="Equipment")
    void SetEquipmentEffectsEnabled(bool bEnabled);
    UFUNCTION(BlueprintCallable, Category="Equipment")
    void SyncEquipmentEffects();

protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UGridInventoryComponent> Inventory;
    UPROPERTY(Transient)
    TWeakObjectPtr<UAbilitySystemComponent> ASC;
    TMap<FGuid, FActiveGameplayEffectHandle> AppliedEffects;
    FDelegateHandle EffectRemovedHandle;
    bool bEffectsEnabled = true;
    bool bSynchronizing = false;
    TWeakObjectPtr<AActor> LastAvatar;
    void ConnectInventory();
    void RemoveOwnedEffects();
    void EffectRemoved(const FActiveGameplayEffect& Effect);
};
