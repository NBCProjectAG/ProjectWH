#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "GridInventoryWidgets.h"
#include "GridInventoryComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Rendering/DrawElements.h"
#include "Types/PaintArgs.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SVirtualWindow.h"
#include "Slate/UMGDragDropOp.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridInventoryPointerTest, "GridInventory.UI.PointerDragThroughHitTestGrid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridInventoryPointerTest::RunTest(const FString& Parameters)
{
    UClass* ScreenClass = LoadClass<UGridInventoryScreenWidget>(nullptr, TEXT("/GridInventory/UI/WBP_InventoryHUD.WBP_InventoryHUD_C"));
    if (!TestNotNull(TEXT("Load shipped HUD"), ScreenClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    auto* Screen = CreateWidget<UGridInventoryScreenWidget>(World, ScreenClass);
    if (!TestNotNull(TEXT("Create shipped HUD"), Screen)) { World->DestroyWorld(false); return false; }
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Inventory = NewObject<UGridInventoryComponent>(Owner);
    Owner->AddInstanceComponent(Inventory);
    Inventory->RegisterComponent();
    FGridItemDefinition Definition;
    Definition.DisplayName = FText::FromString(TEXT("Drag me"));
    Definition.Size = FIntPoint(2, 3);
    UTexture2D* Texture = UTexture2D::CreateTransient(16, 24);
    Definition.Icon = Texture;
    Inventory->InlineDefinitions.Add(TEXT("PointerTest"), Definition);
    Inventory->AddItem(TEXT("PointerTest"), 1);
    const FGuid ItemId = Inventory->GetSlotsView()[0].InstanceId;

    FSlateApplication& Slate = FSlateApplication::Get();
    // A non-native design size exercises ScaleBox coordinate conversion too.
    const FVector2D WindowSize(1488, 984);
    TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(WindowSize);
    Slate.RegisterVirtualWindow(Window);
    Window->SetContent(Screen->TakeWidget());
    Screen->SetInventory(Inventory);
    Screen->SetInventoryWindowOpen(true);
    ON_SCOPE_EXIT
    {
        Slate.CancelDragDrop();
        Screen->SetInventory(nullptr);
        Window->SetContent(SNullWidget::NullWidget);
        Slate.UnregisterVirtualWindow(Window);
        World->DestroyWorld(false);
    };

    // Paint real Slate widgets into their hit-test grid; no direct NativeOnDrop calls.
    const auto Paint = [&]()
    {
        const FVector2D Size = WindowSize;
        FHittestGrid& Grid = Window->GetHittestGrid();
        Grid.SetHittestArea(FVector2D::ZeroVector, Size);
        Grid.Clear();
        Window->SlatePrepass(1.f);
        FSlateWindowElementList Elements(Window);
        FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FPlatformTime::Seconds(), 0.f);
        Window->Paint(Args, FGeometry::MakeRoot(Size, FSlateLayoutTransform()), FSlateRect(0, 0, Size.X, Size.Y),
            Elements, 0, FWidgetStyle(), true);
    };
    const auto HitPath = [&](FVector2D Position)
    {
        TArray<FWidgetAndPointer> Widgets = Window->GetHittestGrid().GetBubblePath(Position, 0.f, false);
        return FWidgetPath(Widgets);
    };
    auto* Bag = CastChecked<UGridInventoryBagWindowWidget>(Screen->WidgetTree->FindWidget(TEXT("InventoryWindow")));
    auto* Panel = CastChecked<UGridInventoryPanelWidget>(Bag->WidgetTree->FindWidget(TEXT("InventoryPanel")));
    auto* Canvas = CastChecked<UCanvasPanel>(Panel->WidgetTree->FindWidget(TEXT("InventoryCanvas")));
    for (const FVector2D Grab : { FVector2D(0.2f, 0.2f), FVector2D(1.7f, 2.7f) })
    {
        UGridInventoryItemWidget* Item = nullptr;
        for (UWidget* Child : Canvas->GetAllChildren())
            if (auto* Candidate = Cast<UGridInventoryItemWidget>(Child))
                if (Candidate->InstanceId == ItemId) { Item = Candidate; break; }
        if (!TestNotNull(TEXT("Rendered item exists"), Item)) return false;
        Paint();
        auto* Icon = Cast<UImage>(Item->WidgetTree->FindWidget(TEXT("ItemIcon")));
        if (!TestNotNull(TEXT("Inventory image exists"), Icon)) return false;
        TestTrue(TEXT("Inventory resolves original texture"), Icon->GetBrush().GetResourceObject() == Texture);
        // Grabbing the bottom-right still anchors the cursor at the TOP-LEFT cell center.
        const FVector2D Start = Item->GetCachedGeometry().LocalToAbsolute(Grab * Panel->CellSize);
        const FVector2D Destination = Canvas->GetCachedGeometry().LocalToAbsolute(FVector2D(5.5f * Panel->CellSize, 7.5f * Panel->CellSize));
        FWidgetPath SourcePath = HitPath(Start);
        FWidgetPath DestinationPath = HitPath(Destination);
        const bool bItemReceivesMouse = TestTrue(TEXT("Hit testing reaches the item, including its background"), SourcePath.ContainsWidget(&Item->TakeWidget().Get()));
        const bool bGridReceivesDrop = TestTrue(TEXT("Hit testing reaches the grid at an empty cell"), DestinationPath.ContainsWidget(&Panel->TakeWidget().Get()));
        if (!bItemReceivesMouse || !bGridReceivesDrop) return false;

        TSet<FKey> HeldButtons; HeldButtons.Add(EKeys::LeftMouseButton);
        const FPointerEvent Down(0, Start, Start, HeldButtons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
        TestTrue(TEXT("Mouse down requests drag detection through Slate"), Slate.RoutePointerDownEvent(SourcePath, Down).IsEventHandled());
        const FVector2D ThresholdPosition = Start + FVector2D(25, 25);
        const FPointerEvent StartDrag(0, ThresholdPosition, Start, HeldButtons, EKeys::Invalid, 0.f, FModifierKeysState());
        Slate.RoutePointerMoveEvent(HitPath(ThresholdPosition), StartDrag, false);
        if (!TestTrue(TEXT("Crossing the drag threshold creates the UMG drag operation"), UWidgetBlueprintLibrary::IsDragDropping())) return false;
        auto* Drag = CastChecked<UGridInventoryDrag>(UWidgetBlueprintLibrary::GetDragDroppingContent());
        TestEqual(TEXT("Preview retains 2x3 footprint"), Drag->ItemSize, FIntPoint(2, 3));
        TestEqual(TEXT("Preview width follows grid"), Drag->PreviewDesignBounds->GetWidthOverride(), 2 * Panel->CellSize);
        TestEqual(TEXT("Preview height follows grid"), Drag->PreviewDesignBounds->GetHeightOverride(), 3 * Panel->CellSize);
        TestTrue(TEXT("Anchor is half of one cell"), Drag->Offset.Equals(FVector2D(-0.25, -1.0 / 6.0)));
        auto* Preview = CastChecked<UGridInventoryItemWidget>(Drag->PreviewDesignBounds->GetContent());
        auto* PreviewIcon = CastChecked<UImage>(Preview->WidgetTree->FindWidget(TEXT("ItemIcon")));
        TestTrue(TEXT("Drag keeps original image"), PreviewIcon->GetBrush().GetResourceObject() == Texture);
        const auto NativeDrag = StaticCastSharedPtr<FUMGDragDropOp>(Slate.GetDragDroppingContent());
        const FVector2D PhysicalSize = Item->GetCachedGeometry().GetLocalSize()
            * Item->GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale();
        TestTrue(TEXT("Decorator keeps physical on-screen size at scaled resolution"),
            NativeDrag->GetDefaultDecorator()->GetDesiredSize().Equals(PhysicalSize, 0.1f));
        Drag->Rotate();
        TestEqual(TEXT("Rotation swaps preview width"), Drag->PreviewDesignBounds->GetWidthOverride(), 3 * Panel->CellSize);
        TestTrue(TEXT("Rotation retains half-cell anchor"), Drag->Offset.Equals(FVector2D(-1.0 / 6.0, -0.25)));
        Drag->Rotate();
        const FPointerEvent Move(0, Destination, ThresholdPosition, HeldButtons, EKeys::Invalid, 0.f, FModifierKeysState());
        Slate.RoutePointerMoveEvent(DestinationPath, Move, false);
        const FPointerEvent Up(0, Destination, Destination, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
        Slate.RoutePointerUpEvent(DestinationPath, Up);
        TestEqual(TEXT("Pointer release moves the item to the target cell"), Inventory->GetItemAt(FIntPoint(5, 7)), ItemId);
        TestEqual(TEXT("All six cells of the moved item are occupied"), Inventory->GetItemAt(FIntPoint(6, 9)), ItemId);
        TestFalse(TEXT("Old cell is released"), Inventory->GetItemAt(FIntPoint(0, 0)).IsValid());
        TestFalse(TEXT("Drag ends after pointer release"), UWidgetBlueprintLibrary::IsDragDropping());
        Inventory->MoveItem(ItemId, FIntPoint(0, 0), false);
    }
    return true;
}
#endif
