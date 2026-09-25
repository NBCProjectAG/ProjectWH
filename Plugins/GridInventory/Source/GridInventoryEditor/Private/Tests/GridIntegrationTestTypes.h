#pragma once
#include "CoreMinimal.h"
#include "GridInventoryComponent.h"
#include "GameplayEffect.h"
#include "GridIntegrationTestTypes.generated.h"

UCLASS()
class UGridPolicyTestComponent : public UGridInventoryComponent
{
    GENERATED_BODY()
public:
    bool bAllowEquip = false;
    bool bAllowUnequip = false;
    mutable int32 EquipChecks = 0;
    mutable int32 UnequipChecks = 0;
    virtual bool CanEquipItemByPolicy_Implementation(FGuid, EGridEquipmentSlot) const override { ++EquipChecks; return bAllowEquip; }
    virtual bool CanUnequipItemByPolicy_Implementation(FGuid, EGridEquipmentSlot) const override { ++UnequipChecks; return bAllowUnequip; }
};

UCLASS()
class UGridBridgeTestEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UGridBridgeTestEffect() { DurationPolicy = EGameplayEffectDurationType::Infinite; }
};
