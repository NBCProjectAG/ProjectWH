#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GridInventoryTypes.h"
#include "GridInventoryComponent.generated.h"

class UGridEquipmentConfig;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGridInventoryChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGridInventoryRequestResult,
    EGridInventoryOperation, Operation, FGuid, InstanceId, EGridInventoryResult, Result);

/** Attach to a replicated actor owned by the requesting connection (PlayerState recommended). */
UCLASS(ClassGroup=(Inventory), Blueprintable, meta=(BlueprintSpawnableComponent))
class GRIDINVENTORYRUNTIME_API UGridInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UGridInventoryComponent();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Equipment")
    TSoftObjectPtr<UGridEquipmentConfig> EquipmentConfig;
    UFUNCTION(BlueprintPure, Category="Inventory|Equipment")
    bool IsEquipmentSlotEnabled(EGridEquipmentSlot EquipmentSlot) const { return EnabledEquipmentParts.IsEnabled(EquipmentSlot); }
    // 현재 활성화된 장비 부위를 값으로 반환합니다.
    UFUNCTION(BlueprintPure, Category="Inventory|Equipment")
    FGridEquipmentParts GetEnabledEquipmentParts() const  {  return EnabledEquipmentParts;  }
    /** Empty equipment only; cannot silently disable an occupied slot. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Equipment")
    bool ConfigureEquipmentParts(const FGridEquipmentParts& Parts);
    virtual void InitializeComponent() override;
    virtual void ReadyForReplication() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual bool ReplicateSubobjects(UActorChannel* Channel, FOutBunch* Bunch, FReplicationFlags* RepFlags) override;

    /** Configure on the component template. Row names are definition IDs. Never supplied by an RPC. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Definitions")
    TObjectPtr<UDataTable> ItemDefinitions;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Definitions")
    TMap<FName, FGridItemDefinition> InlineDefinitions;
    UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category="Inventory|Definitions")
    bool ResolveDefinition(FName DefinitionId, FGridItemDefinition& Definition) const;

    UPROPERTY(BlueprintAssignable, Category="Inventory")
    FGridInventoryChanged OnInventoryChanged;
    /** RPC acknowledgement is not a replication barrier. Redraw from OnInventoryChanged. */
    UPROPERTY(BlueprintAssignable, Category="Inventory")
    FGridInventoryRequestResult OnRequestResult;

    UFUNCTION(BlueprintPure, Category="Inventory")
    FIntPoint GetGridSize() const { return GridSize; }
    UFUNCTION(BlueprintPure, Category="Inventory")
    TArray<FGridInventorySlot> GetSlots() const { return SlotList.Slots; }
    const TArray<FGridInventorySlot>& GetSlotsView() const { return SlotList.Slots; }
    UFUNCTION(BlueprintPure, Category="Inventory")
    bool GetSlot(FGuid InstanceId, FGridInventorySlot& Slot) const;
    UFUNCTION(BlueprintPure, Category="Inventory")
    FGuid GetItemAt(FIntPoint Cell) const;
    UFUNCTION(BlueprintPure, Category="Inventory")
    bool IsRoomAvailable(FIntPoint TopLeft, FIntPoint Size, FGuid IgnoreId = FGuid()) const;
    UFUNCTION(BlueprintPure, Category="Inventory")
    bool FindFirstFit(FIntPoint Size, FIntPoint& TopLeft) const;

    /** All server operations also check authority at runtime. Add returns exact unaccepted remainder. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    bool ConfigureGrid(FIntPoint NewSize);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    FGridAddResult AddItem(FName DefinitionId, int32 Count);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult RemoveItem(FGuid InstanceId, int32 Count);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult MoveItem(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult SplitStack(FGuid InstanceId, int32 Count, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult MergeStacks(FGuid SourceId, FGuid TargetId, int32 Count);
    /** Fill matching bag stacks without moving items or touching equipped/detached items. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult ConsolidateStacks();
    /** Plan a large-items-first layout; if packing fails, keep the complete original layout. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult SortInventory();
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult SetItemDetached(FGuid InstanceId, bool bDetached);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    void ClearInventory();
    /** Copy of every slot for a save file. */
    TArray<FGridInventorySavedSlot> ExportSlots() const;
    /** Server: replace the whole inventory with saved slots (same InstanceIds and places). Slots whose definition no longer resolves or no longer fit are dropped. */
    void ImportSlots(const TArray<FGridInventorySavedSlot>& SavedSlots);

    UFUNCTION(BlueprintPure, Category="Inventory|Equipment")
    FGuid GetEquippedItem(EGridEquipmentSlot EquipmentSlot) const;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult EquipItem(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    /** Atomically return the old equipment to the bag (including the new item's freed cells), or leave both unchanged. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult ReplaceEquippedItem(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    /** (-1,-1) selects the first free position; explicit positions are validated atomically. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory|Server")
    EGridInventoryResult UnequipItem(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);

    /** Additional server rules after structural checks, before mutation. Queries must not change inventory state. */
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Equipment|Policy")
    bool CanEquipItemByPolicy(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot) const;
    virtual bool CanEquipItemByPolicy_Implementation(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot) const;
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Equipment|Policy")
    bool CanUnequipItemByPolicy(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot) const;
    virtual bool CanUnequipItemByPolicy_Implementation(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot) const;

    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestMove(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestSplit(FGuid InstanceId, int32 Count, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestMerge(FGuid SourceId, FGuid TargetId, int32 Count);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestEquip(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestReplaceEquipped(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestUnequip(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestConsolidate();
    UFUNCTION(BlueprintCallable, Category="Inventory|Requests")
    void RequestSort();

    void HandleReplicatedChange();
private:
    UPROPERTY(EditDefaultsOnly, ReplicatedUsing=OnRep_GridSize, Category="Inventory", meta=(AllowPrivateAccess="true"))
    FIntPoint GridSize = FIntPoint(7, 10);
    UPROPERTY(Replicated)
    FGridInventoryList SlotList;
    UPROPERTY(ReplicatedUsing=OnRep_GridSize)
    FGridEquipmentParts EnabledEquipmentParts;
    // Slot indices, not UObject pointers: unresolved subobjects still reserve their cells.
    TArray<int32> Cells;
    double RequestWindowStart = 0;
    int32 RequestsInWindow = 0;
    bool HasServerAuthority() const;
    bool AcceptRequest();
    static bool IsValidGrid(FIntPoint Size);
    bool FitsBounds(FIntPoint TopLeft, FIntPoint Size) const;
    int32 FindIndex(FGuid Id) const;
    void RebuildCells();
    void CommitChange();
    FGridInventorySlot& CreateSlot(FName DefinitionId, int32 Count, int32 MaxStackSize,
        FIntPoint Size, bool bCanRotate, FIntPoint TopLeft, bool bRotated);
    void EraseSlot(int32 Index);
    UFUNCTION()
    void OnRep_GridSize();
    UFUNCTION(Server, Reliable)
    void ServerMove(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(Server, Reliable)
    void ServerSplit(FGuid InstanceId, int32 Count, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(Server, Reliable)
    void ServerMerge(FGuid SourceId, FGuid TargetId, int32 Count);
    UFUNCTION(Server, Reliable)
    void ServerEquip(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    UFUNCTION(Server, Reliable)
    void ServerReplaceEquipped(FGuid InstanceId, EGridEquipmentSlot EquipmentSlot);
    UFUNCTION(Server, Reliable)
    void ServerUnequip(FGuid InstanceId, FIntPoint TopLeft, bool bRotated);
    UFUNCTION(Server, Reliable)
    void ServerConsolidate();
    UFUNCTION(Server, Reliable)
    void ServerSort();
    UFUNCTION(Client, Reliable)
    void ClientResult(EGridInventoryOperation Operation, FGuid InstanceId, EGridInventoryResult Result);
};
