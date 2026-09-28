#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GridInventoryItem.generated.h"

/** Created and mutated only by the inventory. Game-specific weapon state belongs in an adapter. */
UCLASS(BlueprintType)
class GRIDINVENTORYRUNTIME_API UGridInventoryItem : public UObject
{
    GENERATED_BODY()
public:
    virtual bool IsSupportedForNetworking() const override { return true; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
#if UE_WITH_IRIS
    virtual void RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
        UE::Net::EFragmentRegistrationFlags RegistrationFlags) override;
#endif
    UFUNCTION(BlueprintPure, Category="Inventory")
    FName GetDefinitionId() const { return DefinitionId; }
    UFUNCTION(BlueprintPure, Category="Inventory")
    int32 GetQuantity() const { return Quantity; }
    UFUNCTION(BlueprintPure, Category="Inventory")
    int32 GetMaxStackSize() const { return MaxStackSize; }
private:
    friend class UGridInventoryComponent;
    UPROPERTY(ReplicatedUsing=OnRep_State)
    FName DefinitionId;
    UPROPERTY(ReplicatedUsing=OnRep_State)
    int32 Quantity = 0;
    UPROPERTY(ReplicatedUsing=OnRep_State)
    int32 MaxStackSize = 1;
    UFUNCTION()
    void OnRep_State();
};
