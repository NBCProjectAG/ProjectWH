#include "GridIntegrationTestTypes.h"
#include "GridInventoryItem.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridReplacementTest, "GridInventory.Integration.AtomicEquipmentReplacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridReplacementTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridPolicyTestComponent>(Owner);
    Owner->AddInstanceComponent(Inventory); Inventory->RegisterComponent();
    Inventory->ConfigureGrid(FIntPoint(2, 2));
    Inventory->bAllowEquip = Inventory->bAllowUnequip = true;
    FGridEquipmentParts Parts; Parts.bEnableWeaponSlot = true; Inventory->ConfigureEquipmentParts(Parts);
    FGridItemDefinition Old; Old.Size = FIntPoint(2, 2); Old.EquipmentType = EGridEquipmentSlot::Weapon;
    FGridItemDefinition Next = Old; Next.Size = FIntPoint(1, 2);
    FGridItemDefinition Fill = Next; Fill.EquipmentType = EGridEquipmentSlot::None;
    Inventory->InlineDefinitions.Add(TEXT("Old"), Old);
    Inventory->InlineDefinitions.Add(TEXT("Next"), Next);
    Inventory->InlineDefinitions.Add(TEXT("Fill"), Fill);
    Inventory->AddItem(TEXT("Old"), 1);
    FGuid OldId = Inventory->GetSlotsView().Last().InstanceId;
    Inventory->EquipItem(OldId, EGridEquipmentSlot::Weapon);
    Inventory->AddItem(TEXT("Next"), 1);
    FGuid NextId = Inventory->GetSlotsView().Last().InstanceId;
    Inventory->AddItem(TEXT("Fill"), 1);
    FGuid FillId = Inventory->GetSlotsView().Last().InstanceId;
    TestEqual(TEXT("Old gear cannot fit: fail without unequipping"), Inventory->ReplaceEquippedItem(NextId, EGridEquipmentSlot::Weapon), EGridInventoryResult::NoSpace);
    TestEqual(TEXT("NoSpace keeps old equipped"), Inventory->GetEquippedItem(EGridEquipmentSlot::Weapon), OldId);
    TestEqual(TEXT("NoSpace keeps new in bag"), Inventory->GetItemAt(FIntPoint(0, 0)), NextId);
    Inventory->RemoveItem(FillId, 1);
    Inventory->bAllowUnequip = false;
    TestEqual(TEXT("Replacement checks old gear policy"), Inventory->ReplaceEquippedItem(NextId, EGridEquipmentSlot::Weapon), EGridInventoryResult::RejectedByPolicy);
    Inventory->bAllowUnequip = true; Inventory->bAllowEquip = false;
    TestEqual(TEXT("Replacement checks new gear policy"), Inventory->ReplaceEquippedItem(NextId, EGridEquipmentSlot::Weapon), EGridInventoryResult::RejectedByPolicy);
    Inventory->bAllowEquip = true;
    Inventory->RequestReplaceEquipped(NextId, EGridEquipmentSlot::Weapon);
    TestEqual(TEXT("Request path equips new gear"), Inventory->GetEquippedItem(EGridEquipmentSlot::Weapon), NextId);
    TestEqual(TEXT("Old gear occupies cells freed by new gear"), Inventory->GetItemAt(FIntPoint(0, 0)), OldId);
    TestEqual(TEXT("No items lost or duplicated"), Inventory->GetSlotsView().Num(), 2);
    Owner->SetRole(ROLE_SimulatedProxy);
    TestEqual(TEXT("Client cannot replace directly"), Inventory->ReplaceEquippedItem(OldId, EGridEquipmentSlot::Weapon), EGridInventoryResult::NotAuthority);
    return true;
}
#endif
