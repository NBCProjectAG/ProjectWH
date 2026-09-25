#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace GridInventoryTests
{
    struct FFixture
    {
        UWorld* World;
        UGridInventoryComponent* Inventory;
        FFixture()
        {
            const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false)
                .CreatePhysicsScene(false).RequiresHitProxies(false).CreateNavigation(false).CreateAISystem(false);
            World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
                ERHIFeatureLevel::Num, &Values);
            AActor* Owner = World->SpawnActor<AActor>();
            Inventory = NewObject<UGridInventoryComponent>(Owner);
            Owner->AddInstanceComponent(Inventory);
            Inventory->RegisterComponent();
            FGridItemDefinition Small;
            Small.MaxStackSize = 10;
            Inventory->InlineDefinitions.Add(TEXT("Small"), Small);
            FGridItemDefinition Large;
            Large.Size = FIntPoint(2, 3);
            Inventory->InlineDefinitions.Add(TEXT("Large"), Large);
        }
        ~FFixture() { World->DestroyWorld(false); }
        int32 Total() const
        {
            int32 Sum = 0;
            for (const FGridInventorySlot& Slot : Inventory->GetSlotsView()) Sum += Slot.Item->GetQuantity();
            return Sum;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridInventoryPlacementTest, "GridInventory.Core.PlacementAndAuthority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridInventoryPlacementTest::RunTest(const FString& Parameters)
{
    GridInventoryTests::FFixture F;
    auto* I = F.Inventory;
    TestFalse(TEXT("Reject zero grid"), I->ConfigureGrid(FIntPoint(0, 4)));
    TestFalse(TEXT("Reject overflowing grid"), I->ConfigureGrid(FIntPoint(MAX_int32, MAX_int32)));
    TestTrue(TEXT("Configure empty grid"), I->ConfigureGrid(FIntPoint(4, 4)));
    TestEqual(TEXT("Add large"), I->AddItem(TEXT("Large"), 1).Added, 1);
    const FGuid Id = I->GetSlotsView()[0].InstanceId;
    TestFalse(TEXT("Cannot resize occupied grid"), I->ConfigureGrid(FIntPoint(3, 3)));
    TestEqual(TEXT("Overlap rejected"), I->AddItem(TEXT("Large"), 4).Remaining, 3);
    TestEqual(TEXT("Invalid move rejected"), I->MoveItem(Id, FIntPoint(MAX_int32, 0), false), EGridInventoryResult::NoSpace);
    TestEqual(TEXT("Overlap move rejected"), I->MoveItem(Id, FIntPoint(1, 0), false), EGridInventoryResult::NoSpace);
    TestEqual(TEXT("Old cell retained"), I->GetItemAt(FIntPoint(0, 0)), Id);
    TestEqual(TEXT("Foreign identity rejected"), I->MoveItem(FGuid::NewGuid(), FIntPoint(0, 0), false), EGridInventoryResult::InvalidItem);
    TestFalse(TEXT("Zero size invalid"), I->IsRoomAvailable(FIntPoint(0, 0), FIntPoint(0, 0)));
    TestFalse(TEXT("Negative size invalid"), I->IsRoomAvailable(FIntPoint(0, 0), FIntPoint(-1, -1)));
    I->ClearInventory();
    I->AddItem(TEXT("Large"), 1);
    const FGuid NewId = I->GetSlotsView()[0].InstanceId;
    TestEqual(TEXT("Self overlap rotation"), I->MoveItem(NewId, FIntPoint(0, 0), true), EGridInventoryResult::Success);
    TestEqual(TEXT("Rotated occupied cell"), I->GetItemAt(FIntPoint(2, 1)), NewId);
    TestFalse(TEXT("Rotated released cell"), I->GetItemAt(FIntPoint(0, 2)).IsValid());
    I->GetOwner()->SetRole(ROLE_SimulatedProxy);
    TestEqual(TEXT("Client cannot grant"), I->AddItem(TEXT("Small"), 1).Result, EGridInventoryResult::NotAuthority);
    TestEqual(TEXT("Client cannot move"), I->MoveItem(NewId, FIntPoint(1, 1), false), EGridInventoryResult::NotAuthority);
    TestEqual(TEXT("Client cannot remove"), I->RemoveItem(NewId, 1), EGridInventoryResult::NotAuthority);
    I->ClearInventory();
    TestEqual(TEXT("Client clear ignored"), I->GetSlotsView().Num(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridInventoryStackTest, "GridInventory.Core.StackTransactions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridInventoryStackTest::RunTest(const FString& Parameters)
{
    GridInventoryTests::FFixture F;
    auto* I = F.Inventory;
    I->ConfigureGrid(FIntPoint(2, 1));
    const FGridAddResult Added = I->AddItem(TEXT("Small"), 25);
    TestEqual(TEXT("Partial amount"), Added.Added, 20);
    TestEqual(TEXT("Partial remainder"), Added.Remaining, 5);
    TestEqual(TEXT("Partial result"), Added.Result, EGridInventoryResult::Partial);
    TestEqual(TEXT("Huge count bounded by capacity"), I->AddItem(TEXT("Small"), MAX_int32).Remaining, MAX_int32);
    FGuid A = I->GetSlotsView()[0].InstanceId, B = I->GetSlotsView()[1].InstanceId;
    TestEqual(TEXT("Split full grid"), I->SplitStack(A, 2, FIntPoint(1, 0), false), EGridInventoryResult::NoSpace);
    TestEqual(TEXT("Failed split conserves quantity"), F.Total(), 20);
    TestEqual(TEXT("Remove overdraw rejected"), I->RemoveItem(B, 11), EGridInventoryResult::InvalidArgument);
    I->RemoveItem(B, 10);
    TestEqual(TEXT("Split succeeds"), I->SplitStack(A, 3, FIntPoint(1, 0), false), EGridInventoryResult::Success);
    B = I->GetItemAt(FIntPoint(1, 0));
    TestEqual(TEXT("Split conserves quantity"), F.Total(), 10);
    TestEqual(TEXT("Self merge rejected"), I->MergeStacks(A, A, 1), EGridInventoryResult::InvalidArgument);
    TestEqual(TEXT("Negative merge rejected"), I->MergeStacks(B, A, -1), EGridInventoryResult::InvalidArgument);
    TestEqual(TEXT("Merge succeeds"), I->MergeStacks(B, A, 3), EGridInventoryResult::Success);
    TestEqual(TEXT("Merge conserves quantity"), F.Total(), 10);
    TestEqual(TEXT("Empty source removed"), I->GetSlotsView().Num(), 1);
    TestFalse(TEXT("Removed source cell cleared"), I->GetItemAt(FIntPoint(1, 0)).IsValid());
    TestEqual(TEXT("Stale source rejected"), I->RemoveItem(B, 1), EGridInventoryResult::InvalidItem);
    TestEqual(TEXT("Unknown definition"), I->AddItem(TEXT("Missing"), 2).Remaining, 2);
    TestEqual(TEXT("Zero addition"), I->AddItem(TEXT("Small"), 0).Result, EGridInventoryResult::InvalidArgument);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridInventoryDetachedTest, "GridInventory.Core.DetachedAndDefinitions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridInventoryDetachedTest::RunTest(const FString& Parameters)
{
    GridInventoryTests::FFixture F;
    auto* I = F.Inventory;
    I->ConfigureGrid(FIntPoint(1, 1));
    I->AddItem(TEXT("Small"), 1);
    const FGuid A = I->GetSlotsView()[0].InstanceId;
    TestEqual(TEXT("Detach"), I->SetItemDetached(A, true), EGridInventoryResult::Success);
    TestFalse(TEXT("Detached no longer occupies"), I->GetItemAt(FIntPoint(0, 0)).IsValid());
    TestEqual(TEXT("Detached cannot move via client request"), I->MoveItem(A, FIntPoint(0, 0), false), EGridInventoryResult::InvalidArgument);
    I->AddItem(TEXT("Small"), 10);
    TestEqual(TEXT("Detached excluded from auto stacking"), I->GetSlotsView().Num(), 2);
    TestEqual(TEXT("Full grid return rejected"), I->SetItemDetached(A, false), EGridInventoryResult::NoSpace);
    FGridInventorySlot Slot;
    I->GetSlot(A, Slot);
    TestTrue(TEXT("Failed return retains detached state"), Slot.bDetached);
    I->RemoveItem(I->GetItemAt(FIntPoint(0, 0)), 10);
    TestEqual(TEXT("Return succeeds once space exists"), I->SetItemDetached(A, false), EGridInventoryResult::Success);
    TestEqual(TEXT("Identity preserved"), I->GetItemAt(FIntPoint(0, 0)), A);
    I->ClearInventory();
    I->ConfigureGrid(FIntPoint(3, 2));
    TestEqual(TEXT("Auto rotate to fit"), I->AddItem(TEXT("Large"), 1).Added, 1);
    TestTrue(TEXT("Auto rotation recorded"), I->GetSlotsView()[0].bRotated);
    I->ClearInventory();
    I->InlineDefinitions[TEXT("Large")].bCanRotate = false;
    TestEqual(TEXT("No forbidden rotation"), I->AddItem(TEXT("Large"), 1).Result, EGridInventoryResult::NoSpace);
    I->InlineDefinitions[TEXT("Large")].Size = FIntPoint(MAX_int32, 2);
    TestEqual(TEXT("Invalid definition rejected"), I->AddItem(TEXT("Large"), 1).Result, EGridInventoryResult::InvalidItem);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridEquipmentTest, "GridInventory.Core.EquipmentPartsAndTransactions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridEquipmentTest::RunTest(const FString& Parameters)
{
    GridInventoryTests::FFixture F;
    auto* I = F.Inventory;
    FGridEquipmentParts Parts;
    TestFalse(TEXT("All equipment opt-in by default"), Parts.IsEnabled(EGridEquipmentSlot::Weapon));
    Parts.bEnableHeadSlot = Parts.bEnableBodySlot = Parts.bEnableWaistSlot = true;
    Parts.bEnableLegsSlot = Parts.bEnableFeetSlot = Parts.bEnableShouldersSlot = true;
    Parts.bEnableArmsSlot = Parts.bEnableWristsSlot = Parts.bEnableHandsSlot = true;
    Parts.bEnableAccessorySlot = Parts.bEnableRingSlot = Parts.bEnableNeckSlot = Parts.bEnableWeaponSlot = true;
    TestTrue(TEXT("Configure all parts"), I->ConfigureEquipmentParts(Parts));
    for (uint8 Value = 1; Value <= static_cast<uint8>(EGridEquipmentSlot::Neck); ++Value)
    {
        const auto Type = static_cast<EGridEquipmentSlot>(Value);
        const FName Id(*FString::Printf(TEXT("Part%d"), Value));
        FGridItemDefinition Def; Def.EquipmentType = Type;
        I->InlineDefinitions.Add(Id, Def);
        I->AddItem(Id, 1);
        const FGuid Item = I->GetSlotsView().Last().InstanceId;
        TestEqual(TEXT("Part accepts matching gear"), I->EquipItem(Item, Type), EGridInventoryResult::Success);
        TestEqual(TEXT("Part stores same identity"), I->GetEquippedItem(Type), Item);
    }
    TestEqual(TEXT("13 distinct equipped items"), F.Total(), 13);
    TestFalse(TEXT("None is never a part"), I->IsEquipmentSlotEnabled(EGridEquipmentSlot::None));
    TestFalse(TEXT("Cannot disable occupied parts"), I->ConfigureEquipmentParts(FGridEquipmentParts()));
    const FGuid Head = I->GetEquippedItem(EGridEquipmentSlot::Head);
    TestEqual(TEXT("Wrong body part rejected"), I->EquipItem(Head, EGridEquipmentSlot::Body), EGridInventoryResult::InvalidArgument);
    TestEqual(TEXT("Legacy detach API cannot bypass gear"), I->SetItemDetached(Head, false), EGridInventoryResult::InvalidArgument);
    TestEqual(TEXT("Equipped item cannot move directly"), I->MoveItem(Head, FIntPoint(0, 0), false), EGridInventoryResult::InvalidArgument);
    I->AddItem(TEXT("Part1"), 1);
    const FGuid SecondHead = I->GetSlotsView().Last().InstanceId;
    TestEqual(TEXT("Occupied slot rejects replacement"), I->EquipItem(SecondHead, EGridEquipmentSlot::Head), EGridInventoryResult::SlotOccupied);
    I->RemoveItem(SecondHead, 1);
    I->AddItem(TEXT("Small"), 700);
    TestEqual(TEXT("Full bag keeps equipped item"), I->UnequipItem(Head, FIntPoint(-1, -1), false), EGridInventoryResult::NoSpace);
    TestEqual(TEXT("Full bag preserves identity"), I->GetEquippedItem(EGridEquipmentSlot::Head), Head);
    I->RemoveItem(I->GetItemAt(FIntPoint(0, 0)), 10);
    TestEqual(TEXT("Unequip into freed cell"), I->UnequipItem(Head, FIntPoint(0, 0), false), EGridInventoryResult::Success);
    TestFalse(TEXT("Equipment slot cleared"), I->GetEquippedItem(EGridEquipmentSlot::Head).IsValid());
    TestEqual(TEXT("Bag owns same identity"), I->GetItemAt(FIntPoint(0, 0)), Head);
    Parts.bEnableHeadSlot = false;
    TestTrue(TEXT("Disable empty head slot"), I->ConfigureEquipmentParts(Parts));
    TestEqual(TEXT("Disabled slot blocked on server"), I->EquipItem(Head, EGridEquipmentSlot::Head), EGridInventoryResult::InvalidArgument);
    I->GetOwner()->SetRole(ROLE_SimulatedProxy);
    TestEqual(TEXT("Client cannot equip directly"), I->EquipItem(Head, EGridEquipmentSlot::Head), EGridInventoryResult::NotAuthority);
    TestFalse(TEXT("Client cannot enable parts"), I->ConfigureEquipmentParts(FGridEquipmentParts()));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridOrganizeTest, "GridInventory.Core.ConsolidateAndSort",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridOrganizeTest::RunTest(const FString& Parameters)
{
    GridInventoryTests::FFixture F;
    auto* I = F.Inventory;
    I->AddItem(TEXT("Small"), 12);
    const FGuid First = I->GetSlotsView()[0].InstanceId;
    I->SplitStack(First, 4, FIntPoint(6, 9), false);
    I->AddItem(TEXT("Large"), 1);
    const FGuid Large = I->GetSlotsView().Last().InstanceId;
    TestEqual(TEXT("Consolidate fragmented stacks"), I->ConsolidateStacks(), EGridInventoryResult::Success);
    TestEqual(TEXT("Quantity conserved"), F.Total(), 13);
    TestEqual(TEXT("Minimum stack count plus large item"), I->GetSlotsView().Num(), 3);
    FGridInventorySlot Slot;
    I->GetSlot(First, Slot);
    TestEqual(TEXT("Original target filled"), Slot.Item->GetQuantity(), 10);
    TestEqual(TEXT("Sort succeeds"), I->SortInventory(), EGridInventoryResult::Success);
    TestEqual(TEXT("Largest item placed first"), I->GetItemAt(FIntPoint(0, 0)), Large);
    const TArray<FGridInventorySlot> Sorted = I->GetSlotsView();
    I->SortInventory();
    for (const auto& Before : Sorted)
    {
        I->GetSlot(Before.InstanceId, Slot);
        TestEqual(TEXT("Repeated sort stable"), Slot.TopLeft, Before.TopLeft);
    }
    I->SetItemDetached(First, true);
    I->ConsolidateStacks(); I->SortInventory(); I->GetSlot(First, Slot);
    TestTrue(TEXT("Detached item untouched"), Slot.bDetached);
    TestEqual(TEXT("Detached quantity unchanged"), Slot.Item->GetQuantity(), 10);
    I->GetOwner()->SetRole(ROLE_SimulatedProxy);
    TestEqual(TEXT("Client cannot consolidate directly"), I->ConsolidateStacks(), EGridInventoryResult::NotAuthority);
    TestEqual(TEXT("Client cannot sort directly"), I->SortInventory(), EGridInventoryResult::NotAuthority);
    I->GetOwner()->SetRole(ROLE_Authority);
    I->ClearInventory(); I->ConfigureGrid(FIntPoint(5, 4));
    const FIntPoint Sizes[] = {{5,1}, {3,2}, {1,3}, {1,3}, {1,1}, {2,1}};
    const FIntPoint Positions[] = {{0,3}, {2,0}, {0,0}, {1,0}, {2,2}, {3,2}};
    for (int32 Index = 0; Index < 6; ++Index)
    {
        FGridItemDefinition Def; Def.Size = Sizes[Index]; Def.bCanRotate = false;
        const FName Name(*FString::Printf(TEXT("Packed%d"), Index));
        I->InlineDefinitions.Add(Name, Def);
        TestEqual(TEXT("Create packed fixture"), I->AddItem(Name, 1).Added, 1);
        I->MoveItem(I->GetSlotsView().Last().InstanceId, Positions[Index], false);
    }
    const TArray<FGridInventorySlot> Packed = I->GetSlotsView();
    TestEqual(TEXT("Greedy layout failure reported"), I->SortInventory(), EGridInventoryResult::NoSpace);
    for (const auto& Before : Packed)
    {
        I->GetSlot(Before.InstanceId, Slot);
        TestEqual(TEXT("Failed sort preserves entire layout"), Slot.TopLeft, Before.TopLeft);
    }
    TestEqual(TEXT("Failed sort conserves all items"), F.Total(), 6);
    return true;
}
#endif
