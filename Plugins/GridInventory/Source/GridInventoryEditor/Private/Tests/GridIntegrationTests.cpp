#include "GridIntegrationTestTypes.h"
#include "GridEquipmentEffectBridge.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridPolicyTest, "GridInventory.Integration.ServerEquipmentPolicy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridPolicyTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridPolicyTestComponent>(Owner);
    Owner->AddInstanceComponent(Inventory); Inventory->RegisterComponent();
    FGridEquipmentParts Parts; Parts.bEnableHeadSlot = true; Inventory->ConfigureEquipmentParts(Parts);
    FGridItemDefinition Def; Def.EquipmentType = EGridEquipmentSlot::Head;
    Inventory->InlineDefinitions.Add(TEXT("Helmet"), Def); Inventory->AddItem(TEXT("Helmet"), 1);
    const FGuid Id = Inventory->GetSlotsView()[0].InstanceId;
    const auto Head = EGridEquipmentSlot::Head;
    TestEqual(TEXT("Server direct equip honors policy"), Inventory->EquipItem(Id, Head), EGridInventoryResult::RejectedByPolicy);
    Inventory->RequestEquip(Id, Head);
    TestEqual(TEXT("RPC equip also invokes policy"), Inventory->EquipChecks, 2);
    TestEqual(TEXT("Rejection preserves bag position"), Inventory->GetItemAt(FIntPoint(0, 0)), Id);
    Inventory->bAllowEquip = true; Inventory->RequestEquip(Id, Head);
    TestEqual(TEXT("Allowed request equips"), Inventory->GetEquippedItem(Head), Id);
    TestEqual(TEXT("Server direct unequip honors policy"), Inventory->UnequipItem(Id, FIntPoint(0, 0), false), EGridInventoryResult::RejectedByPolicy);
    Inventory->RequestUnequip(Id, FIntPoint(0, 0), false);
    TestEqual(TEXT("RPC unequip also invokes policy"), Inventory->UnequipChecks, 2);
    TestEqual(TEXT("Rejected unequip preserves equipment"), Inventory->GetEquippedItem(Head), Id);
    Inventory->bAllowUnequip = true; Inventory->RequestUnequip(Id, FIntPoint(0, 0), false);
    TestEqual(TEXT("Allowed unequip returns original identity"), Inventory->GetItemAt(FIntPoint(0, 0)), Id);
    const int32 Checks = Inventory->EquipChecks;
    Owner->SetRole(ROLE_SimulatedProxy);
    TestEqual(TEXT("Client cannot run authoritative equip"), Inventory->EquipItem(Id, Head), EGridInventoryResult::NotAuthority);
    TestEqual(TEXT("Policy not run for rejected client mutation"), Inventory->EquipChecks, Checks);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridBridgeTest, "GridInventory.Integration.GASBridgeLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridBridgeTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridInventoryComponent>(Owner);
    Owner->AddInstanceComponent(Inventory); Inventory->RegisterComponent();
    auto* Bridge = NewObject<UGridEquipmentEffectBridge>(Owner);
    Owner->AddInstanceComponent(Bridge); Bridge->RegisterComponent();
    const auto MakeASC = [&]()
    {
        auto* PawnOwner = World->SpawnActor<AActor>();
        auto* ASC = NewObject<UAbilitySystemComponent>(PawnOwner);
        PawnOwner->AddInstanceComponent(ASC); ASC->RegisterComponent();
        ASC->InitAbilityActorInfo(PawnOwner, PawnOwner);
        return ASC;
    };
    auto* First = MakeASC(); auto* Second = MakeASC();
    const auto Count = [](UAbilitySystemComponent* ASC) { return ASC->GetActiveEffects(FGameplayEffectQuery()).Num(); };
    FGridEquipmentParts Parts; Parts.bEnableHeadSlot = true; Inventory->ConfigureEquipmentParts(Parts);
    FGridItemDefinition Def; Def.EquipmentType = EGridEquipmentSlot::Head;
    Inventory->InlineDefinitions.Add(TEXT("Helmet"), Def); Inventory->AddItem(TEXT("Helmet"), 1);
    const FGuid Id = Inventory->GetSlotsView()[0].InstanceId;
    Inventory->EquipItem(Id, EGridEquipmentSlot::Head);
    Bridge->EquipmentEffects.Add(TEXT("Helmet"), UGridBridgeTestEffect::StaticClass());
    Bridge->BindAbilitySystemComponent(First);
    TestEqual(TEXT("Binding before BeginPlay waits for inventory setup"), Count(First), 0);
    Owner->DispatchBeginPlay();
    TestEqual(TEXT("BeginPlay applies already-equipped item"), Count(First), 1);
    Bridge->BindAbilitySystemComponent(First);
    Inventory->HandleReplicatedChange(); Inventory->SortInventory();
    TestEqual(TEXT("Repeat bind and inventory refresh do not stack effects"), Count(First), 1);
    const auto OtherSpec = First->MakeOutgoingSpec(UGridBridgeTestEffect::StaticClass(), 1.f, First->MakeEffectContext());
    const auto OtherEffect = First->ApplyGameplayEffectSpecToSelf(*OtherSpec.Data.Get());
    Bridge->BindAbilitySystemComponent(Second);
    TestEqual(TEXT("Old ASC keeps unrelated effects only"), Count(First), 1);
    TestTrue(TEXT("Unrelated effect survives"), First->GetActiveGameplayEffect(OtherEffect) != nullptr);
    TestEqual(TEXT("New ASC receives equipped effect"), Count(Second), 1);
    Bridge->UnbindAbilitySystemComponent(First);
    TestEqual(TEXT("Late departing Pawn cannot unbind the new ASC"), Count(Second), 1);
    Bridge->SetEquipmentEffectsEnabled(false); Inventory->HandleReplicatedChange();
    TestEqual(TEXT("Death suppression survives inventory refresh"), Count(Second), 0);
    Bridge->SetEquipmentEffectsEnabled(true);
    TestEqual(TEXT("Explicit resume restores one effect"), Count(Second), 1);
    Second->RemoveActiveGameplayEffect(Second->GetActiveEffects(FGameplayEffectQuery())[0]);
    TestEqual(TEXT("External removal does not immediately reapply"), Count(Second), 0);
    Bridge->SyncEquipmentEffects();
    TestEqual(TEXT("Explicit resync handles removed effect"), Count(Second), 1);
    Inventory->UnequipItem(Id, FIntPoint(-1, -1), false);
    TestEqual(TEXT("Unequip removes owned effect"), Count(Second), 0);
    Inventory->EquipItem(Id, EGridEquipmentSlot::Head);
    Inventory->ClearInventory();
    TestEqual(TEXT("Clear also removes equipped effect"), Count(Second), 0);
    Inventory->AddItem(TEXT("Helmet"), 1);
    Inventory->EquipItem(Inventory->GetSlotsView()[0].InstanceId, EGridEquipmentSlot::Head);
    Bridge->UnbindAbilitySystemComponent(Second);
    TestEqual(TEXT("Unpossession removes equipped effect"), Count(Second), 0);
    Bridge->BindAbilitySystemComponent(Second);
    Bridge->DestroyComponent();
    TestEqual(TEXT("EndPlay cleans applied effects"), Count(Second), 0);
    Inventory->HandleReplicatedChange();
    TestEqual(TEXT("EndPlay unsubscribes inventory events"), Count(Second), 0);
    auto* OwnerASC = NewObject<UAbilitySystemComponent>(Owner);
    Owner->AddInstanceComponent(OwnerASC); OwnerASC->RegisterComponent();
    auto* AutoBridge = NewObject<UGridEquipmentEffectBridge>(Owner);
    AutoBridge->EquipmentEffects.Add(TEXT("Helmet"), UGridBridgeTestEffect::StaticClass());
    AutoBridge->bAutoBindAbilitySystem = true;
    Owner->AddInstanceComponent(AutoBridge); AutoBridge->RegisterComponent();
    static_cast<UActorComponent*>(AutoBridge)->TickComponent(0.f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Auto binding waits for ActorInfo"), Count(OwnerASC), 0);
    OwnerASC->InitAbilityActorInfo(Owner, Owner);
    static_cast<UActorComponent*>(AutoBridge)->TickComponent(0.f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Auto binding detects late ActorInfo without project callback"), Count(OwnerASC), 1);
    AutoBridge->SetEquipmentEffectsEnabled(false);
    static_cast<UActorComponent*>(AutoBridge)->TickComponent(0.f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Auto binding preserves death suppression"), Count(OwnerASC), 0);
    AutoBridge->SetEquipmentEffectsEnabled(true);
    TestEqual(TEXT("Resume restores automatic bridge effect"), Count(OwnerASC), 1);
    AutoBridge->DestroyComponent();
    TestEqual(TEXT("Automatic bridge teardown cleans its effect"), Count(OwnerASC), 0);
    return true;
}
#endif
