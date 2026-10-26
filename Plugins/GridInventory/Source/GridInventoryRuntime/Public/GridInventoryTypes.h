#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "GridInventoryTypes.generated.h"

class UGridInventoryComponent;
class UGridInventoryItem;
class UTexture2D;

UENUM(BlueprintType)
enum class EGridEquipmentSlot : uint8
{
    None, Head, Body, Legs, Arms, Weapon, Waist, Feet, Shoulders, Wrists, Hands, Accessory, Ring, Neck
};

/** All parts are opt-in. These checkboxes are independent from window-opening preferences. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYRUNTIME_API FGridEquipmentParts
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableHeadSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableBodySlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableWaistSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableLegsSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableFeetSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableShouldersSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableArmsSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableWristsSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableHandsSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableAccessorySlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableRingSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableNeckSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment Parts")
    bool bEnableWeaponSlot = false;

    bool IsEnabled(EGridEquipmentSlot Slot) const;
};

/** Row name is the definition ID. MaxStackSize=1 means non-stackable. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYRUNTIME_API FGridItemDefinition : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item",
    meta=(HideFromDataTableEditorColumn))
    FText DisplayName;
    /** Presentation asset, resolved locally by UI; never loaded by the dedicated server. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item|Appearance")
    TSoftObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item")
    FIntPoint Size = FIntPoint(1, 1);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item", meta=(ClampMin="1"))
    int32 MaxStackSize = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item")
    bool bCanRotate = true;
    /** Equipment must be non-stackable (MaxStackSize=1). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item")
    EGridEquipmentSlot EquipmentType = EGridEquipmentSlot::None;
};

UENUM(BlueprintType)
enum class EGridInventoryResult : uint8
{
    Success, Partial, NoSpace, InvalidItem, InvalidArgument, NotAuthority, RateLimited, SlotOccupied, RejectedByPolicy
};

UENUM(BlueprintType)
enum class EGridInventoryOperation : uint8 { Move, Split, Merge, Equip, Unequip, Consolidate, Sort };

USTRUCT(BlueprintType)
struct GRIDINVENTORYRUNTIME_API FGridAddResult
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    EGridInventoryResult Result = EGridInventoryResult::InvalidArgument;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    int32 Added = 0;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    int32 Remaining = 0;
        // 아이템 옵션 추가 호출로 새로 생성한 슬롯 ID. 생성 순서대로 저장.
        // 기존 스택의 수량만 늘어난 경우는 포함하지 않음.
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TArray<FGuid> CreatedInstanceIds;
};

/** Geometry is independent of the item subobject's arrival order. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYRUNTIME_API FGridInventorySlot : public FFastArraySerializerItem
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FGuid InstanceId;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TObjectPtr<UGridInventoryItem> Item = nullptr;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FIntPoint TopLeft = FIntPoint::ZeroValue;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FIntPoint Size = FIntPoint(1, 1);
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bRotated = false;
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bCanRotate = true;
    /** Owned but outside the grid, e.g. equipped. Only a server adapter may set this. */
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bDetached = false;
    UPROPERTY(BlueprintReadOnly, Category="Equipment")
    EGridEquipmentSlot EquipmentType = EGridEquipmentSlot::None;
    UPROPERTY(BlueprintReadOnly, Category="Equipment")
    EGridEquipmentSlot EquippedSlot = EGridEquipmentSlot::None;

    FIntPoint GetOccupiedSize() const { return bRotated ? FIntPoint(Size.Y, Size.X) : Size; }
};

/** Saved copy of one slot. InstanceId is kept so per-instance data (rolled stats etc.) still matches after a restore. */
USTRUCT()
struct GRIDINVENTORYRUNTIME_API FGridInventorySavedSlot
{
    GENERATED_BODY()
    UPROPERTY()
    FGuid InstanceId;
    UPROPERTY()
    FName DefinitionId;
    UPROPERTY()
    int32 Quantity = 0;
    UPROPERTY()
    FIntPoint TopLeft = FIntPoint::ZeroValue;
    UPROPERTY()
    bool bRotated = false;
    UPROPERTY()
    bool bDetached = false;
    UPROPERTY()
    EGridEquipmentSlot EquippedSlot = EGridEquipmentSlot::None;
};

USTRUCT()
struct GRIDINVENTORYRUNTIME_API FGridInventoryList : public FFastArraySerializer
{
    GENERATED_BODY()
    UPROPERTY()
    TArray<FGridInventorySlot> Slots;
    UPROPERTY(NotReplicated)
    TObjectPtr<UGridInventoryComponent> Owner = nullptr;
    bool NetDeltaSerialize(FNetDeltaSerializeInfo& Params)
    {
        return FastArrayDeltaSerialize<FGridInventorySlot, FGridInventoryList>(Slots, Params, *this);
    }
    void PostReplicatedReceive(const FPostReplicatedReceiveParameters& Parameters);
};

template<> struct TStructOpsTypeTraits<FGridInventoryList> : TStructOpsTypeTraitsBase2<FGridInventoryList>
{
    enum { WithNetDeltaSerializer = true };
};
