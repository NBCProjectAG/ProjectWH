#include "Misc/AutomationTest.h"
#include "GridInventoryWidgets.h"
#include "GridEquipmentConfig.h"
#include "GridInventoryComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/CanvasPanel.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Input/DragAndDrop.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
struct FGridInventoryWidgetTestAccess
{
    static FReply KeyDown(UGridInventoryScreenWidget* Widget, FKey Key, bool bRepeat = false)
    {
        return Widget->NativeOnKeyDown(FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, bRepeat, 0, 0));
    }
    static bool DropOnEquipment(UGridEquipmentSlotWidget* Widget, UGridInventoryDrag* Drag)
    {
        return Widget->NativeOnDrop(FGeometry(), FDragDropEvent(FPointerEvent(), nullptr), Drag);
    }
    static bool DropOnGrid(UGridInventoryPanelWidget* Widget, UGridInventoryDrag* Drag, FIntPoint Target)
    {
        const auto* Canvas = CastChecked<UCanvasPanel>(Widget->WidgetTree->FindWidget(TEXT("InventoryCanvas")));
        const FVector2D Position = Canvas->GetCachedGeometry().LocalToAbsolute(FVector2D((Target.X + 0.5f) * Widget->CellSize, (Target.Y + 0.5f) * Widget->CellSize));
        const FPointerEvent Pointer(0, Position, Position, TSet<FKey>(), EKeys::LeftMouseButton, 0, FModifierKeysState());
        return Widget->NativeOnDrop(FGeometry(), FDragDropEvent(Pointer, nullptr), Drag);
    }
    static FReply DoubleClick(UGridInventoryItemWidget* Widget)
    {
        const FPointerEvent Pointer(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::LeftMouseButton, 0, FModifierKeysState());
        return Widget->NativeOnMouseButtonDoubleClick(FGeometry(), Pointer);
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridInventoryUITest, "GridInventory.UI.WindowModesAndPartVisibility",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridInventoryUITest::RunTest(const FString& Parameters)
{
    UClass* ScreenClass = LoadClass<UGridInventoryScreenWidget>(nullptr, TEXT("/GridInventory/UI/WBP_InventoryHUD.WBP_InventoryHUD_C"));
    if (!TestNotNull(TEXT("Editable HUD asset loads"), ScreenClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    UGridInventoryScreenWidget* Screen = CreateWidget<UGridInventoryScreenWidget>(World, ScreenClass);
    if (!TestNotNull(TEXT("Instantiate real Blueprint widget tree"), Screen)) { World->DestroyWorld(false); return false; }
    auto* Bag = Cast<UGridInventoryBagWindowWidget>(Screen->WidgetTree->FindWidget(TEXT("InventoryWindow")));
    auto* Equipment = Cast<UGridEquipmentWindowWidget>(Screen->WidgetTree->FindWidget(TEXT("EquipmentWindow")));
    TestNotNull(TEXT("Separate inventory Widget Blueprint"), Bag);
    auto* Panel = Bag ? Cast<UGridInventoryPanelWidget>(Bag->WidgetTree->FindWidget(TEXT("InventoryPanel"))) : nullptr;
    if (TestNotNull(TEXT("Inventory panel is bound in nested window"), Panel))
    {
        TestNotNull(TEXT("Grid cell template assigned"), Panel->CellWidgetClass.Get());
        TestNotNull(TEXT("Grid item template assigned"), Panel->ItemWidgetClass.Get());
    }
    if (!TestNotNull(TEXT("Separate equipment Widget Blueprint"), Equipment)) { World->DestroyWorld(false); return false; }
    Screen->bOpenEquipmentAndInventoryTogether = false;
    Screen->SetInventoryWindowOpen(false);
    Screen->SetEquipmentWindowOpen(false);
    Screen->ToggleInventoryWindow();
    TestTrue(TEXT("I opens inventory independently"), Screen->IsInventoryWindowOpen());
    TestFalse(TEXT("I does not open equipment"), Screen->IsEquipmentWindowOpen());
    TestEqual(TEXT("Equipment is actually hidden"), Equipment->GetVisibility(), ESlateVisibility::Collapsed);
    Screen->ToggleEquipmentWindow();
    Screen->SetInventoryWindowOpen(false);
    TestTrue(TEXT("Closing inventory leaves equipment open"), Screen->IsEquipmentWindowOpen());
    Screen->bOpenEquipmentAndInventoryTogether = true;
    Screen->SetInventoryWindowOpen(false);
    TestFalse(TEXT("Tied close hides equipment"), Screen->IsEquipmentWindowOpen());
    Screen->ToggleEquipmentWindow();
    TestTrue(TEXT("Tied equipment toggle opens inventory"), Screen->IsInventoryWindowOpen());
    TestEqual(TEXT("Inventory actually visible"), Bag->GetVisibility(), ESlateVisibility::Visible);

    AActor* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridInventoryComponent>(Owner);
    Owner->AddInstanceComponent(Inventory);
    Inventory->RegisterComponent();
    FGridItemDefinition Def;
    Inventory->InlineDefinitions.Add(TEXT("TestItem"), Def);
    Inventory->AddItem(TEXT("TestItem"), 1);
    if (Panel)
    {
        Panel->Refresh(Inventory);
        const auto* Canvas = Cast<UCanvasPanel>(Panel->WidgetTree->FindWidget(TEXT("InventoryCanvas")));
        if (TestNotNull(TEXT("Grid canvas exists"), Canvas))
            TestEqual(TEXT("70 visible cell widgets and one item widget generated"), Canvas->GetChildrenCount(), 71);
    }
    Equipment->Refresh(Inventory);
    TArray<UWidget*> Widgets;
    Equipment->WidgetTree->GetAllWidgets(Widgets);
    int32 PartCount = 0;
    for (UWidget* Widget : Widgets)
        if (auto* Part = Cast<UGridEquipmentSlotWidget>(Widget))
        {
            ++PartCount;
            TestEqual(TEXT("Unchecked parts hidden"), Part->GetVisibility(), ESlateVisibility::Collapsed);
        }
    TestEqual(TEXT("All 13 editable part locations exist"), PartCount, 13);
    FGridEquipmentParts Parts; Parts.bEnableHeadSlot = true; Parts.bEnableRingSlot = true;
    Inventory->ConfigureEquipmentParts(Parts);
    Equipment->Refresh(Inventory);
    for (UWidget* Widget : Widgets)
        if (auto* Part = Cast<UGridEquipmentSlotWidget>(Widget))
            TestEqual(TEXT("Only checked parts visible"), Part->GetVisibility(), Parts.IsEnabled(Part->EquipmentSlot) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    TestNotNull(TEXT("Silhouette independent of part visibility"), Equipment->WidgetTree->FindWidget(TEXT("SilhouetteTorso")));
    TestTrue(TEXT("Window tie setting did not change parts"), Inventory->IsEquipmentSlotEnabled(EGridEquipmentSlot::Ring));
    Screen->SetEquipmentWindowOpen(false);
    TestTrue(TEXT("Closing windows does not unequip or disable parts"), Inventory->IsEquipmentSlotEnabled(EGridEquipmentSlot::Head));

    // Exercise real Blueprint button delegates and native drop handlers, not only server APIs.
    Screen->TakeWidget();
    Screen->SetInventory(Inventory);
    Screen->bOpenEquipmentAndInventoryTogether = false;
    Screen->SetEquipmentWindowOpen(false);
    Screen->EquipmentToggleKey = EKeys::U;
    TestFalse(TEXT("Old equipment key no longer consumed"), FGridInventoryWidgetTestAccess::KeyDown(Screen, EKeys::E).IsEventHandled());
    TestTrue(TEXT("Configurable equipment key handled"), FGridInventoryWidgetTestAccess::KeyDown(Screen, EKeys::U).IsEventHandled());
    TestTrue(TEXT("U opens equipment"), Screen->IsEquipmentWindowOpen());
    FGridInventoryWidgetTestAccess::KeyDown(Screen, EKeys::U, true);
    TestTrue(TEXT("Holding toggle key does not repeatedly toggle"), Screen->IsEquipmentWindowOpen());
    Screen->bEnableBuiltInHotkeys = false;
    Screen->SetEquipmentWindowOpen(false);
    TestFalse(TEXT("Enhanced Input mode leaves keys unhandled"), FGridInventoryWidgetTestAccess::KeyDown(Screen, EKeys::U).IsEventHandled());
    TestFalse(TEXT("Disabled hotkey cannot open window"), Screen->IsEquipmentWindowOpen());
    Screen->ToggleEquipmentWindow();
    TestTrue(TEXT("Game action can still call public toggle"), Screen->IsEquipmentWindowOpen());
    Screen->SetInventoryWindowOpen(false);
    Screen->SetEquipmentWindowOpen(false);
    auto* Toggle = Cast<UButton>(Screen->WidgetTree->FindWidget(TEXT("InventoryToggleButton")));
    auto* Close = Cast<UButton>(Bag->WidgetTree->FindWidget(TEXT("CloseButton")));
    if (TestNotNull(TEXT("Inventory toggle button bound"), Toggle) && TestNotNull(TEXT("Inventory close button bound"), Close))
    {
        Toggle->OnClicked.Broadcast();
        TestTrue(TEXT("Actual toggle button opens inventory"), Screen->IsInventoryWindowOpen());
        TestFalse(TEXT("Actual toggle button leaves equipment closed"), Screen->IsEquipmentWindowOpen());
        Close->OnClicked.Broadcast();
        TestFalse(TEXT("Actual close button closes inventory"), Screen->IsInventoryWindowOpen());
    }
    Def.EquipmentType = EGridEquipmentSlot::Head;
    Def.DisplayName = FText::FromString(TEXT("Helmet"));
    UTexture2D* HelmetIcon = UTexture2D::CreateTransient(32, 32);
    Def.Icon = HelmetIcon;
    Inventory->InlineDefinitions.Add(TEXT("Helmet"), Def);
    Inventory->AddItem(TEXT("Helmet"), 1);
    const FGuid Helmet = Inventory->GetSlotsView().Last().InstanceId;
    auto* HeadWidget = Cast<UGridEquipmentSlotWidget>(Equipment->WidgetTree->FindWidget(TEXT("HeadSlot")));
    if (TestNotNull(TEXT("Head drop target exists"), HeadWidget) && Panel)
    {
        auto* Drag = NewObject<UGridInventoryDrag>();
        Drag->Inventory = Inventory;
        Drag->InstanceId = Helmet;
        TestTrue(TEXT("UMG equipment target handles drop"), FGridInventoryWidgetTestAccess::DropOnEquipment(HeadWidget, Drag));
        TestEqual(TEXT("UMG drop actually equips"), Inventory->GetEquippedItem(EGridEquipmentSlot::Head), Helmet);
        auto* Image = Cast<UImage>(HeadWidget->WidgetTree->FindWidget(TEXT("ItemIcon")));
        if (TestNotNull(TEXT("Equipment image bound"), Image))
            TestTrue(TEXT("Equipment shows original item texture"), Image->GetBrush().GetResourceObject() == HelmetIcon);
        TestTrue(TEXT("UMG bag target handles return drop"), FGridInventoryWidgetTestAccess::DropOnGrid(Panel, Drag, FIntPoint(1, 0)));
        TestEqual(TEXT("UMG return places item in requested grid cell"), Inventory->GetItemAt(FIntPoint(1, 0)), Helmet);
        if (Image) TestTrue(TEXT("Unequip clears old equipment image"), Image->GetBrush().GetResourceObject() == nullptr);
        auto* Canvas = CastChecked<UCanvasPanel>(Panel->WidgetTree->FindWidget(TEXT("InventoryCanvas")));
        for (UWidget* Child : Canvas->GetAllChildren())
            if (auto* Item = Cast<UGridInventoryItemWidget>(Child))
                if (Item->InstanceId == Helmet) { FGridInventoryWidgetTestAccess::DoubleClick(Item); break; }
        TestEqual(TEXT("UMG double click equips from bag"), Inventory->GetEquippedItem(EGridEquipmentSlot::Head), Helmet);
    }
    FGridItemDefinition StackDef; StackDef.MaxStackSize = 10;
    Inventory->InlineDefinitions.Add(TEXT("Stack"), StackDef);
    Inventory->AddItem(TEXT("Stack"), 10);
    const FGuid Stack = Inventory->GetSlotsView().Last().InstanceId;
    Inventory->SplitStack(Stack, 3, FIntPoint(6, 9), false);
    auto* Consolidate = Cast<UButton>(Bag->WidgetTree->FindWidget(TEXT("ConsolidateButton")));
    auto* Sort = Cast<UButton>(Bag->WidgetTree->FindWidget(TEXT("SortButton")));
    if (TestNotNull(TEXT("Consolidate button exists"), Consolidate) && TestNotNull(TEXT("Sort button exists"), Sort))
    {
        Consolidate->OnClicked.Broadcast();
        TestFalse(TEXT("Consolidate button removes redundant stack"), Inventory->GetItemAt(FIntPoint(6, 9)).IsValid());
        Inventory->MoveItem(Stack, FIntPoint(6, 9), false);
        Sort->OnClicked.Broadcast();
        TestFalse(TEXT("Sort button packs items toward origin"), Inventory->GetItemAt(FIntPoint(6, 9)).IsValid());
        TestEqual(TEXT("Organize leaves equipment intact"), Inventory->GetEquippedItem(EGridEquipmentSlot::Head), Helmet);
    }
    Screen->SetInventory(nullptr);
    World->DestroyWorld(false);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridEquipmentIconPersistenceTest, "GridInventory.UI.EquipmentIconPersistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGridEquipmentIconPersistenceTest::RunTest(const FString& Parameters)
{
    UClass* ScreenClass = LoadClass<UGridInventoryScreenWidget>(nullptr, TEXT("/GridInventory/UI/WBP_InventoryHUD.WBP_InventoryHUD_C"));
    if (!TestNotNull(TEXT("Load shipped HUD"), ScreenClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    auto* Screen = CreateWidget<UGridInventoryScreenWidget>(World, ScreenClass);
    if (!TestNotNull(TEXT("Create HUD"), Screen)) { World->DestroyWorld(false); return false; }
    ON_SCOPE_EXIT { Screen->SetInventory(nullptr); World->DestroyWorld(false); };
    auto* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridInventoryComponent>(Owner);
    Owner->AddInstanceComponent(Inventory);
    Inventory->RegisterComponent();
    FGridEquipmentParts Parts;
    Parts.bEnableHeadSlot = Parts.bEnableWeaponSlot = true;
    Inventory->ConfigureEquipmentParts(Parts);
    UTexture2D* HelmetIcon = UTexture2D::CreateTransient(32, 48);
    UTexture2D* SwordIcon = UTexture2D::CreateTransient(24, 64);
    FGridItemDefinition Helmet; Helmet.Icon = HelmetIcon; Helmet.EquipmentType = EGridEquipmentSlot::Head;
    FGridItemDefinition Sword; Sword.Icon = SwordIcon; Sword.EquipmentType = EGridEquipmentSlot::Weapon;
    Inventory->InlineDefinitions.Add(TEXT("HelmetIconTest"), Helmet);
    Inventory->InlineDefinitions.Add(TEXT("SwordIconTest"), Sword);
    Inventory->AddItem(TEXT("HelmetIconTest"), 1);
    const FGuid HelmetId = Inventory->GetSlotsView().Last().InstanceId;
    Inventory->AddItem(TEXT("SwordIconTest"), 1);
    const FGuid SwordId = Inventory->GetSlotsView().Last().InstanceId;
    // Reopening the HUD may bind an already-equipped inventory before Slate construction.
    Inventory->EquipItem(HelmetId, EGridEquipmentSlot::Head);
    Inventory->EquipItem(SwordId, EGridEquipmentSlot::Weapon);
    Screen->SetInventory(Inventory);
    const auto CheckIcons = [&]()
    {
        auto* Equipment = CastChecked<UGridEquipmentWindowWidget>(Screen->WidgetTree->FindWidget(TEXT("EquipmentWindow")));
        for (const TCHAR* Name : { TEXT("HeadSlot"), TEXT("WeaponSlot") })
        {
            auto* Part = Cast<UGridEquipmentSlotWidget>(Equipment->WidgetTree->FindWidget(Name));
            if (!TestNotNull(TEXT("Equipment slot exists"), Part)) continue;
            auto* Icon = Cast<UImage>(Part->WidgetTree->FindWidget(TEXT("ItemIcon")));
            if (!TestNotNull(TEXT("Equipment image exists"), Icon)) continue;
            UTexture2D* Expected = Part->EquipmentSlot == EGridEquipmentSlot::Head ? HelmetIcon : SwordIcon;
            TestTrue(TEXT("Equipped image retains its own texture"), Icon->GetBrush().GetResourceObject() == Expected);
            TestEqual(TEXT("Equipped image remains visible"), Icon->GetVisibility(), ESlateVisibility::HitTestInvisible);
        }
    };
    CheckIcons();
    Screen->TakeWidget();
    CheckIcons();
    for (int32 Cycle = 0; Cycle < 3; ++Cycle)
    {
        Screen->SetEquipmentWindowOpen(false);
        Screen->SetInventoryWindowOpen(false);
        Inventory->ConsolidateStacks();
        Inventory->SortInventory();
        Inventory->HandleReplicatedChange();
        Screen->SetEquipmentWindowOpen(true);
        CheckIcons();
    }
    Inventory->UnequipItem(HelmetId, FIntPoint(-1, -1), false);
    Inventory->EquipItem(HelmetId, EGridEquipmentSlot::Head);
    CheckIcons();
    Screen->SetInventory(nullptr);
    Screen = CreateWidget<UGridInventoryScreenWidget>(World, ScreenClass);
    Screen->SetInventory(Inventory);
    Screen->TakeWidget();
    CheckIcons();
    return true;
}
#endif
