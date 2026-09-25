#include "GridEquipmentConfig.h"

bool FGridEquipmentParts::IsEnabled(EGridEquipmentSlot Slot) const
{
    switch (Slot)
    {
    case EGridEquipmentSlot::Head: return bEnableHeadSlot;
    case EGridEquipmentSlot::Body: return bEnableBodySlot;
    case EGridEquipmentSlot::Waist: return bEnableWaistSlot;
    case EGridEquipmentSlot::Legs: return bEnableLegsSlot;
    case EGridEquipmentSlot::Feet: return bEnableFeetSlot;
    case EGridEquipmentSlot::Shoulders: return bEnableShouldersSlot;
    case EGridEquipmentSlot::Arms: return bEnableArmsSlot;
    case EGridEquipmentSlot::Wrists: return bEnableWristsSlot;
    case EGridEquipmentSlot::Hands: return bEnableHandsSlot;
    case EGridEquipmentSlot::Accessory: return bEnableAccessorySlot;
    case EGridEquipmentSlot::Ring: return bEnableRingSlot;
    case EGridEquipmentSlot::Neck: return bEnableNeckSlot;
    case EGridEquipmentSlot::Weapon: return bEnableWeaponSlot;
    default: return false;
    }
}
