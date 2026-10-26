#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridEquipmentConfig.h"
#include "Engine/ActorChannel.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Net/UnrealNetwork.h"

UGridInventoryComponent::UGridInventoryComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    bWantsInitializeComponent = true;
    SetIsReplicatedByDefault(true);
    bReplicateUsingRegisteredSubObjectList = true;
    SlotList.Owner = this;
}

void UGridInventoryComponent::InitializeComponent()
{
    Super::InitializeComponent();
    SlotList.Owner = this;
    if (HasServerAuthority() && !IsValidGrid(GridSize))
    {
        UE_LOG(LogTemp, Warning, TEXT("Invalid GridInventory size; using 7x10."));
        GridSize = FIntPoint(7, 10);
    }
    if (HasServerAuthority())
        if (UGridEquipmentConfig* Config = EquipmentConfig.LoadSynchronous()) EnabledEquipmentParts = Config->EnabledParts;
    RebuildCells();
}

void UGridInventoryComponent::ReadyForReplication()
{
    Super::ReadyForReplication();
    if (HasServerAuthority())
    {
        for (const FGridInventorySlot& Slot : SlotList.Slots)
        {
            if (IsValid(Slot.Item)) AddReplicatedSubObject(Slot.Item, COND_OwnerOnly);
        }
    }
}

void UGridInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UGridInventoryComponent, GridSize, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UGridInventoryComponent, SlotList, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UGridInventoryComponent, EnabledEquipmentParts, COND_OwnerOnly);
}

bool UGridInventoryComponent::ReplicateSubobjects(UActorChannel* Channel, FOutBunch* Bunch, FReplicationFlags* RepFlags)
{
    bool bWrote = Super::ReplicateSubobjects(Channel, Bunch, RepFlags);
    // Compatibility with a host actor using the legacy replication path. Iris uses the registry.
    if (RepFlags->bNetOwner)
    {
        for (const FGridInventorySlot& Slot : SlotList.Slots)
        {
            if (IsValid(Slot.Item)) bWrote |= Channel->ReplicateSubobject(Slot.Item, *Bunch, *RepFlags);
        }
    }
    return bWrote;
}

bool UGridInventoryComponent::ResolveDefinition_Implementation(FName Id, FGridItemDefinition& Definition) const
{
    if (const FGridItemDefinition* Inline = InlineDefinitions.Find(Id))
    {
        Definition = *Inline;
        return true;
    }
    if (ItemDefinitions && ItemDefinitions->GetRowStruct() &&
        ItemDefinitions->GetRowStruct()->IsChildOf(FGridItemDefinition::StaticStruct()))
    {
        if (const FGridItemDefinition* Row = ItemDefinitions->FindRow<FGridItemDefinition>(Id, TEXT("GridInventory"), false))
        {
            Definition = *Row;
            return true;
        }
    }
    return false;
}

bool UGridInventoryComponent::HasServerAuthority() const
{
    return GetOwner() && GetOwner()->HasAuthority();
}

bool UGridInventoryComponent::IsValidGrid(FIntPoint Size)
{
    return Size.X > 0 && Size.Y > 0 && Size.X <= 128 && Size.Y <= 128 && Size.X * Size.Y <= 4096;
}

bool UGridInventoryComponent::FitsBounds(FIntPoint P, FIntPoint Size) const
{
    // Subtraction avoids signed overflow from malicious coordinates / definition data.
    return IsValidGrid(GridSize) && Size.X > 0 && Size.Y > 0 && Size.X <= GridSize.X && Size.Y <= GridSize.Y
        && P.X >= 0 && P.Y >= 0 && P.X <= GridSize.X - Size.X && P.Y <= GridSize.Y - Size.Y;
}

int32 UGridInventoryComponent::FindIndex(FGuid Id) const
{
    return Id.IsValid() ? SlotList.Slots.IndexOfByPredicate(
        [Id](const FGridInventorySlot& Slot) { return Slot.InstanceId == Id; }) : INDEX_NONE;
}

bool UGridInventoryComponent::GetSlot(FGuid Id, FGridInventorySlot& Slot) const
{
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE) { Slot = FGridInventorySlot(); return false; }
    Slot = SlotList.Slots[Index];
    return true;
}

FGuid UGridInventoryComponent::GetItemAt(FIntPoint Cell) const
{
    if (!FitsBounds(Cell, FIntPoint(1, 1))) return FGuid();
    const int32 CellIndex = Cell.Y * GridSize.X + Cell.X;
    if (!Cells.IsValidIndex(CellIndex)) return FGuid();
    const int32 SlotIndex = Cells[CellIndex];
    return SlotList.Slots.IsValidIndex(SlotIndex) ? SlotList.Slots[SlotIndex].InstanceId : FGuid();
}

bool UGridInventoryComponent::IsRoomAvailable(FIntPoint P, FIntPoint Size, FGuid IgnoreId) const
{
    if (!FitsBounds(P, Size)) return false;
    // Rectangle checks remain correct before initialization and while UObject references are unresolved.
    for (const FGridInventorySlot& Slot : SlotList.Slots)
    {
        if (Slot.bDetached || (IgnoreId.IsValid() && Slot.InstanceId == IgnoreId)) continue;
        const FIntPoint Other = Slot.GetOccupiedSize();
        if (!FitsBounds(Slot.TopLeft, Other)) continue;
        if (P.X < Slot.TopLeft.X + Other.X && P.X + Size.X > Slot.TopLeft.X &&
            P.Y < Slot.TopLeft.Y + Other.Y && P.Y + Size.Y > Slot.TopLeft.Y) return false;
    }
    return true;
}

bool UGridInventoryComponent::FindFirstFit(FIntPoint Size, FIntPoint& P) const
{
    P = FIntPoint(-1, -1);
    if (!FitsBounds(FIntPoint::ZeroValue, Size)) return false;
    for (int32 Y = 0; Y <= GridSize.Y - Size.Y; ++Y)
    for (int32 X = 0; X <= GridSize.X - Size.X; ++X)
    {
        if (IsRoomAvailable(FIntPoint(X, Y), Size)) { P = FIntPoint(X, Y); return true; }
    }
    return false;
}

void UGridInventoryComponent::RebuildCells()
{
    Cells.Init(INDEX_NONE, IsValidGrid(GridSize) ? GridSize.X * GridSize.Y : 0);
    for (int32 Index = 0; Index < SlotList.Slots.Num(); ++Index)
    {
        const FGridInventorySlot& Slot = SlotList.Slots[Index];
        const FIntPoint Size = Slot.GetOccupiedSize();
        if (Slot.bDetached || !FitsBounds(Slot.TopLeft, Size)) continue;
        for (int32 Y = Slot.TopLeft.Y; Y < Slot.TopLeft.Y + Size.Y; ++Y)
        for (int32 X = Slot.TopLeft.X; X < Slot.TopLeft.X + Size.X; ++X)
            Cells[Y * GridSize.X + X] = Index;
    }
}

void UGridInventoryComponent::HandleReplicatedChange()
{
    RebuildCells();
    OnInventoryChanged.Broadcast();
}

void FGridInventoryList::PostReplicatedReceive(const FPostReplicatedReceiveParameters& Parameters)
{
    if (Owner) Owner->HandleReplicatedChange();
}

void UGridInventoryComponent::OnRep_GridSize() { HandleReplicatedChange(); }

void UGridInventoryComponent::CommitChange()
{
    RebuildCells();
    GetOwner()->FlushNetDormancy();
    GetOwner()->ForceNetUpdate();
    OnInventoryChanged.Broadcast();
}

bool UGridInventoryComponent::ConfigureGrid(FIntPoint Size)
{
    if (!HasServerAuthority() || !SlotList.Slots.IsEmpty() || !IsValidGrid(Size)) return false;
    GridSize = Size;
    CommitChange();
    return true;
}

FGridInventorySlot& UGridInventoryComponent::CreateSlot(FName Id, int32 Count, int32 MaxStack,
    FIntPoint Size, bool bCanRotate, FIntPoint P, bool bRotated)
{
    UGridInventoryItem* Item = NewObject<UGridInventoryItem>(this);
    Item->DefinitionId = Id;
    Item->Quantity = Count;
    Item->MaxStackSize = MaxStack;
    FGridInventorySlot& Slot = SlotList.Slots.AddDefaulted_GetRef();
    Slot.InstanceId = FGuid::NewGuid();
    Slot.Item = Item;
    Slot.TopLeft = P;
    Slot.Size = Size;
    Slot.bCanRotate = bCanRotate;
    Slot.bRotated = bRotated;
    SlotList.MarkItemDirty(Slot);
    if (IsReadyForReplication()) AddReplicatedSubObject(Item, COND_OwnerOnly);
    return Slot;
}

void UGridInventoryComponent::EraseSlot(int32 Index)
{
    if (UGridInventoryItem* Item = SlotList.Slots[Index].Item)
    {
        if (IsReadyForReplication()) DestroyReplicatedSubObjectOnRemotePeers(Item);
        RemoveReplicatedSubObject(Item);
    }
    SlotList.Slots.RemoveAt(Index);
    SlotList.MarkArrayDirty();
}

FGridAddResult UGridInventoryComponent::AddItem(FName Id, int32 Count)
{
    FGridAddResult Result;
    Result.Remaining = FMath::Max(0, Count);
    if (!HasServerAuthority()) { Result.Result = EGridInventoryResult::NotAuthority; return Result; }
    if (Count <= 0 || Id.IsNone()) return Result;
    FGridItemDefinition Def;
    if (!ResolveDefinition(Id, Def) || !IsValidGrid(Def.Size) || Def.MaxStackSize <= 0
        || static_cast<uint8>(Def.EquipmentType) > static_cast<uint8>(EGridEquipmentSlot::Neck)
        || (Def.EquipmentType != EGridEquipmentSlot::None && Def.MaxStackSize != 1))
    {
        Result.Result = EGridInventoryResult::InvalidItem;
        return Result;
    }
    for (FGridInventorySlot& Slot : SlotList.Slots)
    {
        UGridInventoryItem* Item = Slot.Item;
        if (Result.Remaining == 0) break;
        if (Slot.bDetached || !Item || Item->DefinitionId != Id || Item->MaxStackSize != Def.MaxStackSize
            || Slot.Size != Def.Size || Slot.bCanRotate != Def.bCanRotate) continue;
        const int32 Added = FMath::Min(Result.Remaining, Item->MaxStackSize - Item->Quantity);
        if (Added <= 0) continue;
        Item->Quantity += Added;
        Result.Remaining -= Added;
        SlotList.MarkItemDirty(Slot);
    }
    while (Result.Remaining > 0 && SlotList.Slots.Num() < 4096)
    {
        FIntPoint P;
        bool bRotated = false;
        if (!FindFirstFit(Def.Size, P))
        {
            if (!Def.bCanRotate || !FindFirstFit(FIntPoint(Def.Size.Y, Def.Size.X), P)) break;
            bRotated = true;
        }
        const int32 Added = FMath::Min(Def.MaxStackSize, Result.Remaining);
        FGridInventorySlot& NewSlot = CreateSlot(Id, Added, Def.MaxStackSize, Def.Size, Def.bCanRotate, P, bRotated);
        NewSlot.EquipmentType = Def.EquipmentType;

        Result.CreatedInstanceIds.Add(NewSlot.InstanceId);

        Result.Remaining -= Added;
    }
    Result.Added = Count - Result.Remaining;
    Result.Result = Result.Remaining == 0 ? EGridInventoryResult::Success
        : (Result.Added > 0 ? EGridInventoryResult::Partial : EGridInventoryResult::NoSpace);
    if (Result.Added > 0) CommitChange();
    return Result;
}

EGridInventoryResult UGridInventoryComponent::RemoveItem(FGuid Id, int32 Count)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE || !SlotList.Slots[Index].Item) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (Count <= 0 || Count > Slot.Item->Quantity) return EGridInventoryResult::InvalidArgument;
    if (Count == Slot.Item->Quantity) EraseSlot(Index);
    else { Slot.Item->Quantity -= Count; SlotList.MarkItemDirty(Slot); }
    CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::MoveItem(FGuid Id, FIntPoint P, bool bRotated)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (Slot.bDetached || (bRotated && !Slot.bCanRotate)) return EGridInventoryResult::InvalidArgument;
    const FIntPoint Size = bRotated ? FIntPoint(Slot.Size.Y, Slot.Size.X) : Slot.Size;
    if (!IsRoomAvailable(P, Size, Id)) return EGridInventoryResult::NoSpace;
    Slot.TopLeft = P;
    Slot.bRotated = bRotated;
    SlotList.MarkItemDirty(Slot);
    CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::SplitStack(FGuid Id, int32 Count, FIntPoint P, bool bRotated)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE || !SlotList.Slots[Index].Item) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (Slot.bDetached || Count <= 0 || Count >= Slot.Item->Quantity || (bRotated && !Slot.bCanRotate))
        return EGridInventoryResult::InvalidArgument;
    const FIntPoint Size = bRotated ? FIntPoint(Slot.Size.Y, Slot.Size.X) : Slot.Size;
    if (SlotList.Slots.Num() >= 4096 || !IsRoomAvailable(P, Size)) return EGridInventoryResult::NoSpace;
    const FGridInventorySlot Copy = Slot; // CreateSlot may reallocate the array.
    Slot.Item->Quantity -= Count;
    SlotList.MarkItemDirty(Slot);
    CreateSlot(Copy.Item->DefinitionId, Count, Copy.Item->MaxStackSize, Copy.Size, Copy.bCanRotate, P, bRotated);
    CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::MergeStacks(FGuid SourceId, FGuid TargetId, int32 Count)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 SourceIndex = FindIndex(SourceId), TargetIndex = FindIndex(TargetId);
    if (SourceIndex == INDEX_NONE || TargetIndex == INDEX_NONE) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Source = SlotList.Slots[SourceIndex];
    FGridInventorySlot& Target = SlotList.Slots[TargetIndex];
    if (!Source.Item || !Target.Item) return EGridInventoryResult::InvalidItem;
    if (SourceId == TargetId || Source.bDetached || Target.bDetached || Count <= 0 || Count > Source.Item->Quantity
        || Source.Item->DefinitionId != Target.Item->DefinitionId || Source.Size != Target.Size
        || Source.bCanRotate != Target.bCanRotate || Source.Item->MaxStackSize != Target.Item->MaxStackSize)
        return EGridInventoryResult::InvalidArgument;
    if (Count > Target.Item->MaxStackSize - Target.Item->Quantity) return EGridInventoryResult::NoSpace;
    Target.Item->Quantity += Count;
    Source.Item->Quantity -= Count;
    SlotList.MarkItemDirty(Target);
    if (Source.Item->Quantity == 0) EraseSlot(SourceIndex);
    else SlotList.MarkItemDirty(Source);
    CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::ConsolidateStacks()
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    bool bChanged = false;
    for (int32 TargetIndex = 0; TargetIndex < SlotList.Slots.Num(); ++TargetIndex)
    {
        for (int32 SourceIndex = TargetIndex + 1; SourceIndex < SlotList.Slots.Num();)
        {
            FGridInventorySlot& Target = SlotList.Slots[TargetIndex];
            FGridInventorySlot& Source = SlotList.Slots[SourceIndex];
            if (!Target.Item || Target.bDetached || Target.Item->Quantity >= Target.Item->MaxStackSize) break;
            if (!Source.Item || Source.bDetached || Source.Item->DefinitionId != Target.Item->DefinitionId
                || Source.Size != Target.Size || Source.bCanRotate != Target.bCanRotate
                || Source.EquipmentType != Target.EquipmentType || Source.Item->MaxStackSize != Target.Item->MaxStackSize)
            { ++SourceIndex; continue; }
            const int32 Count = FMath::Min(Source.Item->Quantity, Target.Item->MaxStackSize - Target.Item->Quantity);
            Target.Item->Quantity += Count;
            Source.Item->Quantity -= Count;
            SlotList.MarkItemDirty(Target);
            bChanged = true;
            if (Source.Item->Quantity == 0) EraseSlot(SourceIndex);
            else { SlotList.MarkItemDirty(Source); ++SourceIndex; }
        }
    }
    if (bChanged) CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::SortInventory()
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    TArray<int32> Order;
    for (int32 Index = 0; Index < SlotList.Slots.Num(); ++Index)
        if (!SlotList.Slots[Index].bDetached) Order.Add(Index);
    Order.Sort([this](int32 A, int32 B)
    {
        const FGridInventorySlot& Left = SlotList.Slots[A];
        const FGridInventorySlot& Right = SlotList.Slots[B];
        const int32 LeftArea = Left.Size.X * Left.Size.Y, RightArea = Right.Size.X * Right.Size.Y;
        if (LeftArea != RightArea) return LeftArea > RightArea;
        const FName LeftId = Left.Item ? Left.Item->DefinitionId : NAME_None;
        const FName RightId = Right.Item ? Right.Item->DefinitionId : NAME_None;
        return LeftId != RightId ? LeftId.LexicalLess(RightId) : A < B;
    });
    struct FPlacement { int32 Index; FIntPoint Position; bool bRotated; };
    TArray<FPlacement> Plan;
    TBitArray<> Occupied(false, GridSize.X * GridSize.Y);
    for (int32 Index : Order)
    {
        const FGridInventorySlot& Entry = SlotList.Slots[Index];
        bool bPlaced = false;
        for (int32 Rotation = 0; Rotation < (Entry.bCanRotate && Entry.Size.X != Entry.Size.Y ? 2 : 1) && !bPlaced; ++Rotation)
        {
            const bool bRotated = Rotation == 0 ? Entry.bRotated : !Entry.bRotated;
            const FIntPoint Size = bRotated ? FIntPoint(Entry.Size.Y, Entry.Size.X) : Entry.Size;
            for (int32 Y = 0; Y <= GridSize.Y - Size.Y && !bPlaced; ++Y)
            for (int32 X = 0; X <= GridSize.X - Size.X && !bPlaced; ++X)
            {
                bool bFree = true;
                for (int32 DY = 0; DY < Size.Y && bFree; ++DY)
                for (int32 DX = 0; DX < Size.X && bFree; ++DX)
                    bFree = !Occupied[(Y + DY) * GridSize.X + X + DX];
                if (!bFree) continue;
                Plan.Add({ Index, FIntPoint(X, Y), bRotated });
                for (int32 DY = 0; DY < Size.Y; ++DY)
                for (int32 DX = 0; DX < Size.X; ++DX) Occupied[(Y + DY) * GridSize.X + X + DX] = true;
                bPlaced = true;
            }
        }
        if (!bPlaced) return EGridInventoryResult::NoSpace; // No live state was touched.
    }
    bool bChanged = false;
    for (const FPlacement& Placement : Plan)
    {
        FGridInventorySlot& Entry = SlotList.Slots[Placement.Index];
        if (Entry.TopLeft == Placement.Position && Entry.bRotated == Placement.bRotated) continue;
        Entry.TopLeft = Placement.Position;
        Entry.bRotated = Placement.bRotated;
        SlotList.MarkItemDirty(Entry);
        bChanged = true;
    }
    if (bChanged) CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::SetItemDetached(FGuid Id, bool bDetached)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (Slot.EquippedSlot != EGridEquipmentSlot::None) return EGridInventoryResult::InvalidArgument;
    if (Slot.bDetached == bDetached) return EGridInventoryResult::Success;
    FIntPoint P = Slot.TopLeft;
    if (!bDetached && !FindFirstFit(Slot.GetOccupiedSize(), P)) return EGridInventoryResult::NoSpace;
    Slot.bDetached = bDetached;
    Slot.TopLeft = P;
    SlotList.MarkItemDirty(Slot);
    CommitChange();
    return EGridInventoryResult::Success;
}

void UGridInventoryComponent::ClearInventory()
{
    if (!HasServerAuthority() || SlotList.Slots.IsEmpty()) return;
    for (int32 Index = SlotList.Slots.Num() - 1; Index >= 0; --Index) EraseSlot(Index);
    CommitChange();
}

TArray<FGridInventorySavedSlot> UGridInventoryComponent::ExportSlots() const
{
    TArray<FGridInventorySavedSlot> SavedSlots;
    for (const FGridInventorySlot& Slot : SlotList.Slots)
    {
        if (!Slot.Item) continue;
        FGridInventorySavedSlot& Saved = SavedSlots.AddDefaulted_GetRef();
        Saved.InstanceId = Slot.InstanceId;
        Saved.DefinitionId = Slot.Item->GetDefinitionId();
        Saved.Quantity = Slot.Item->GetQuantity();
        Saved.TopLeft = Slot.TopLeft;
        Saved.bRotated = Slot.bRotated;
        Saved.bDetached = Slot.bDetached;
        Saved.EquippedSlot = Slot.EquippedSlot;
    }
    return SavedSlots;
}

void UGridInventoryComponent::ImportSlots(const TArray<FGridInventorySavedSlot>& SavedSlots)
{
    if (!HasServerAuthority()) return;
    for (int32 Index = SlotList.Slots.Num() - 1; Index >= 0; --Index) EraseSlot(Index);
    for (const FGridInventorySavedSlot& Saved : SavedSlots)
    {
        FGridItemDefinition Def;
        if (!Saved.InstanceId.IsValid() || Saved.Quantity <= 0 || !ResolveDefinition(Saved.DefinitionId, Def)
            || !IsValidGrid(Def.Size) || Def.MaxStackSize <= 0 || FindIndex(Saved.InstanceId) != INDEX_NONE)
        {
            UE_LOG(LogTemp, Warning, TEXT("[GridInventory] Dropped saved item %s (%s)"), *Saved.DefinitionId.ToString(), *Saved.InstanceId.ToString());
            continue;
        }
        const bool bRotated = Saved.bRotated && Def.bCanRotate;
        const FIntPoint OccupiedSize = bRotated ? FIntPoint(Def.Size.Y, Def.Size.X) : Def.Size;
        const bool bEquipped = Saved.EquippedSlot != EGridEquipmentSlot::None;
        const bool bPlaceable = bEquipped
            ? Saved.EquippedSlot == Def.EquipmentType && IsEquipmentSlotEnabled(Saved.EquippedSlot) && !GetEquippedItem(Saved.EquippedSlot).IsValid()
            : Saved.bDetached || IsRoomAvailable(Saved.TopLeft, OccupiedSize);
        if (!bPlaceable)
        {
            UE_LOG(LogTemp, Warning, TEXT("[GridInventory] Saved item %s no longer fits"), *Saved.DefinitionId.ToString());
            continue;
        }
        FGridInventorySlot& Slot = CreateSlot(Saved.DefinitionId, FMath::Min(Saved.Quantity, Def.MaxStackSize), Def.MaxStackSize,
            Def.Size, Def.bCanRotate, Saved.TopLeft, bRotated);
        Slot.InstanceId = Saved.InstanceId;
        Slot.EquipmentType = Def.EquipmentType;
        Slot.bDetached = bEquipped || Saved.bDetached;
        Slot.EquippedSlot = Saved.EquippedSlot;
        SlotList.MarkItemDirty(Slot);
    }
    CommitChange();
}

FGuid UGridInventoryComponent::GetEquippedItem(EGridEquipmentSlot EquipmentSlot) const
{
    if (EquipmentSlot == EGridEquipmentSlot::None) return FGuid();
    for (const FGridInventorySlot& Slot : SlotList.Slots)
        if (Slot.EquippedSlot == EquipmentSlot) return Slot.InstanceId;
    return FGuid();
}

EGridInventoryResult UGridInventoryComponent::EquipItem(FGuid Id, EGridEquipmentSlot EquipmentSlot)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE || !SlotList.Slots[Index].Item) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (!IsEquipmentSlotEnabled(EquipmentSlot) || EquipmentSlot != Slot.EquipmentType
        || Slot.Item->GetQuantity() != 1) return EGridInventoryResult::InvalidArgument;
    if (Slot.EquippedSlot == EquipmentSlot) return EGridInventoryResult::Success;
    if (Slot.bDetached) return EGridInventoryResult::InvalidArgument;
    if (GetEquippedItem(EquipmentSlot).IsValid()) return EGridInventoryResult::SlotOccupied;
    if (!CanEquipItemByPolicy(Id, EquipmentSlot)) return EGridInventoryResult::RejectedByPolicy;
    Slot.EquippedSlot = EquipmentSlot;
    Slot.bDetached = true;
    SlotList.MarkItemDirty(Slot);
    CommitChange();
    return EGridInventoryResult::Success;
}

EGridInventoryResult UGridInventoryComponent::ReplaceEquippedItem(FGuid Id, EGridEquipmentSlot Part)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const FGuid PreviousId = GetEquippedItem(Part);
    if (!PreviousId.IsValid() || PreviousId == Id) return EquipItem(Id, Part);
    const int32 NextIndex = FindIndex(Id), PreviousIndex = FindIndex(PreviousId);
    if (NextIndex == INDEX_NONE || PreviousIndex == INDEX_NONE) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Next = SlotList.Slots[NextIndex];
    FGridInventorySlot& Previous = SlotList.Slots[PreviousIndex];
    if (!Next.Item || !Previous.Item) return EGridInventoryResult::InvalidItem;
    if (!IsEquipmentSlotEnabled(Part) || Next.EquipmentType != Part || Next.Item->GetQuantity() != 1
        || Next.bDetached || Next.EquippedSlot != EGridEquipmentSlot::None) return EGridInventoryResult::InvalidArgument;
    if (!CanUnequipItemByPolicy(PreviousId, Part) || !CanEquipItemByPolicy(Id, Part)) return EGridInventoryResult::RejectedByPolicy;
    FIntPoint Destination(-1, -1);
    bool bDestinationRotated = Previous.bRotated;
    bool bFound = false;
    for (int32 Pass = 0; Pass < (Previous.bCanRotate ? 2 : 1) && !bFound; ++Pass)
    {
        bDestinationRotated = Pass == 0 ? Previous.bRotated : !Previous.bRotated;
        const FIntPoint Size = bDestinationRotated ? FIntPoint(Previous.Size.Y, Previous.Size.X) : Previous.Size;
        if (IsRoomAvailable(Next.TopLeft, Size, Id)) { Destination = Next.TopLeft; bFound = true; }
        for (int32 Y = 0; Y <= GridSize.Y - Size.Y && !bFound; ++Y)
            for (int32 X = 0; X <= GridSize.X - Size.X && !bFound; ++X)
                if (IsRoomAvailable(FIntPoint(X, Y), Size, Id)) { Destination = FIntPoint(X, Y); bFound = true; }
    }
    if (!bFound) return EGridInventoryResult::NoSpace;
    Previous.TopLeft = Destination;
    Previous.bRotated = bDestinationRotated;
    Previous.bDetached = false;
    Previous.EquippedSlot = EGridEquipmentSlot::None;
    Next.bDetached = true;
    Next.EquippedSlot = Part;
    SlotList.MarkItemDirty(Previous);
    SlotList.MarkItemDirty(Next);
    CommitChange();
    return EGridInventoryResult::Success;
}

bool UGridInventoryComponent::ConfigureEquipmentParts(const FGridEquipmentParts& Parts)
{
    if (!HasServerAuthority()) return false;
    for (const FGridInventorySlot& Slot : SlotList.Slots)
        if (Slot.EquippedSlot != EGridEquipmentSlot::None && !Parts.IsEnabled(Slot.EquippedSlot)) return false;
    EnabledEquipmentParts = Parts;
    CommitChange();
    return true;
}

bool UGridInventoryComponent::CanEquipItemByPolicy_Implementation(FGuid, EGridEquipmentSlot) const { return true; }
bool UGridInventoryComponent::CanUnequipItemByPolicy_Implementation(FGuid, EGridEquipmentSlot) const { return true; }

EGridInventoryResult UGridInventoryComponent::UnequipItem(FGuid Id, FIntPoint P, bool bRotated)
{
    if (!HasServerAuthority()) return EGridInventoryResult::NotAuthority;
    const int32 Index = FindIndex(Id);
    if (Index == INDEX_NONE) return EGridInventoryResult::InvalidItem;
    FGridInventorySlot& Slot = SlotList.Slots[Index];
    if (Slot.EquippedSlot == EGridEquipmentSlot::None || (bRotated && !Slot.bCanRotate))
        return EGridInventoryResult::InvalidArgument;
    const FIntPoint Size = bRotated ? FIntPoint(Slot.Size.Y, Slot.Size.X) : Slot.Size;
    if (P == FIntPoint(-1, -1))
    {
        if (!FindFirstFit(Size, P)) return EGridInventoryResult::NoSpace;
    }
    else if (!IsRoomAvailable(P, Size)) return EGridInventoryResult::NoSpace;
    if (!CanUnequipItemByPolicy(Id, Slot.EquippedSlot)) return EGridInventoryResult::RejectedByPolicy;
    Slot.TopLeft = P;
    Slot.bRotated = bRotated;
    Slot.bDetached = false;
    Slot.EquippedSlot = EGridEquipmentSlot::None;
    SlotList.MarkItemDirty(Slot);
    CommitChange();
    return EGridInventoryResult::Success;
}

bool UGridInventoryComponent::AcceptRequest()
{
    const double Now = FPlatformTime::Seconds();
    if (Now - RequestWindowStart >= 1.0) { RequestWindowStart = Now; RequestsInWindow = 0; }
    return ++RequestsInWindow <= 30;
}

void UGridInventoryComponent::RequestMove(FGuid Id, FIntPoint P, bool bRotated) { ServerMove(Id, P, bRotated); }
void UGridInventoryComponent::RequestSplit(FGuid Id, int32 Count, FIntPoint P, bool bRotated) { ServerSplit(Id, Count, P, bRotated); }
void UGridInventoryComponent::RequestMerge(FGuid Source, FGuid Target, int32 Count) { ServerMerge(Source, Target, Count); }
void UGridInventoryComponent::RequestEquip(FGuid Id, EGridEquipmentSlot Slot) { ServerEquip(Id, Slot); }
void UGridInventoryComponent::RequestReplaceEquipped(FGuid Id, EGridEquipmentSlot Slot) { ServerReplaceEquipped(Id, Slot); }
void UGridInventoryComponent::RequestUnequip(FGuid Id, FIntPoint P, bool bRotated) { ServerUnequip(Id, P, bRotated); }
void UGridInventoryComponent::RequestConsolidate() { ServerConsolidate(); }
void UGridInventoryComponent::RequestSort() { ServerSort(); }

void UGridInventoryComponent::ServerConsolidate_Implementation()
{
    ClientResult(EGridInventoryOperation::Consolidate, FGuid(), AcceptRequest() ? ConsolidateStacks() : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ServerSort_Implementation()
{
    ClientResult(EGridInventoryOperation::Sort, FGuid(), AcceptRequest() ? SortInventory() : EGridInventoryResult::RateLimited);
}

void UGridInventoryComponent::ServerEquip_Implementation(FGuid Id, EGridEquipmentSlot Slot)
{
    ClientResult(EGridInventoryOperation::Equip, Id, AcceptRequest() ? EquipItem(Id, Slot) : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ServerReplaceEquipped_Implementation(FGuid Id, EGridEquipmentSlot Slot)
{
    ClientResult(EGridInventoryOperation::Equip, Id, AcceptRequest() ? ReplaceEquippedItem(Id, Slot) : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ServerUnequip_Implementation(FGuid Id, FIntPoint P, bool bRotated)
{
    ClientResult(EGridInventoryOperation::Unequip, Id, AcceptRequest() ? UnequipItem(Id, P, bRotated) : EGridInventoryResult::RateLimited);
}

void UGridInventoryComponent::ServerMove_Implementation(FGuid Id, FIntPoint P, bool bRotated)
{
    ClientResult(EGridInventoryOperation::Move, Id, AcceptRequest() ? MoveItem(Id, P, bRotated) : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ServerSplit_Implementation(FGuid Id, int32 Count, FIntPoint P, bool bRotated)
{
    ClientResult(EGridInventoryOperation::Split, Id, AcceptRequest() ? SplitStack(Id, Count, P, bRotated) : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ServerMerge_Implementation(FGuid Source, FGuid Target, int32 Count)
{
    ClientResult(EGridInventoryOperation::Merge, Source, AcceptRequest() ? MergeStacks(Source, Target, Count) : EGridInventoryResult::RateLimited);
}
void UGridInventoryComponent::ClientResult_Implementation(EGridInventoryOperation Operation, FGuid Id, EGridInventoryResult Result)
{
    OnRequestResult.Broadcast(Operation, Id, Result);
}
