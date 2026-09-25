#include "GridInventoryBuildUICommandlet.h"
#include "GridInventoryWidgets.h"
#include "GridEquipmentConfig.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/ScaleBoxSlot.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Runtime/Launch/Resources/Version.h"
#include "UObject/SavePackage.h"

namespace GridInventoryUIBuilder
{
    const FLinearColor Ink(0.035f, 0.048f, 0.065f);
    const FLinearColor Panel(0.065f, 0.083f, 0.106f);
    const FLinearColor Muted(0.52f, 0.62f, 0.67f);
    const FLinearColor Accent(0.30f, 0.83f, 0.67f);

    template<typename T> T* Widget(UWidgetTree* Tree, const TCHAR* Name)
    {
        T* Result = NewObject<T>(Tree, T::StaticClass(), Name, RF_Transactional);
        Result->bIsVariable = true;
        return Result;
    }
    void RegisterWidgetNames(UWidgetBlueprint* BP)
    {
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 7)
        BP->ForEachSourceWidget([BP](UWidget* Widget)
        {
            if (!BP->WidgetVariableNameToGuidMap.Contains(Widget->GetFName())) BP->OnVariableAdded(Widget->GetFName());
        });
#endif
    }
    UCanvasPanelSlot* At(UCanvasPanel* Canvas, UWidget* Child, float X, float Y, float W, float H)
    {
        UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Child);
        Slot->SetPosition(FVector2D(X, Y));
        Slot->SetSize(FVector2D(W, H));
        return Slot;
    }
    UBorder* Box(UWidgetTree* Tree, UCanvasPanel* Canvas, const TCHAR* Name,
        float X, float Y, float W, float H, FLinearColor Color)
    {
        UBorder* Border = Widget<UBorder>(Tree, Name);
        Border->SetBrushColor(Color);
        Border->SetVisibility(ESlateVisibility::HitTestInvisible);
        At(Canvas, Border, X, Y, W, H);
        return Border;
    }
    UTextBlock* Text(UWidgetTree* Tree, UCanvasPanel* Canvas, const TCHAR* Name, const TCHAR* Value,
        float X, float Y, float W, float H, int32 FontSize, FLinearColor Color = FLinearColor::White)
    {
        UTextBlock* Label = Widget<UTextBlock>(Tree, Name);
        Label->SetText(FText::FromString(Value));
        FSlateFontInfo Font = Label->GetFont();
        Font.Size = FontSize;
        Label->SetFont(Font);
        Label->SetColorAndOpacity(Color);
        Label->SetVisibility(ESlateVisibility::HitTestInvisible);
        At(Canvas, Label, X, Y, W, H);
        return Label;
    }
    void Fill(UCanvasPanel* Canvas, UWidget* Child, float Inset = 0)
    {
        UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Child);
        Slot->SetAnchors(FAnchors(0, 0, 1, 1));
        Slot->SetOffsets(FMargin(Inset));
    }
    bool AddItemIcon(UWidgetBlueprint* BP, bool bEquipment)
    {
        if (BP->WidgetTree->FindWidget(TEXT("ItemIcon"))) return false;
        UCanvasPanel* Root = Cast<UCanvasPanel>(BP->WidgetTree->RootWidget);
        if (!Root) return false; // Preserve custom roots; their designer can add ItemIcon explicitly.
        UScaleBox* Scale = Widget<UScaleBox>(BP->WidgetTree, TEXT("ItemIconScale"));
        Scale->SetStretch(EStretch::ScaleToFit);
        Scale->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (bEquipment) At(Root, Scale, 10, 30, 104, 36);
        else Fill(Root, Scale, 5);
        CastChecked<UCanvasPanelSlot>(Scale->Slot)->SetZOrder(1);
        UImage* Icon = Widget<UImage>(BP->WidgetTree, TEXT("ItemIcon"));
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
        Scale->AddChild(Icon);
        CastChecked<UScaleBoxSlot>(Icon->Slot)->SetHorizontalAlignment(HAlign_Center);
        CastChecked<UScaleBoxSlot>(Icon->Slot)->SetVerticalAlignment(VAlign_Center);
        for (const TCHAR* LabelName : { TEXT("ItemName"), TEXT("QuantityText"), TEXT("SlotLabel") })
            if (UWidget* Label = BP->WidgetTree->FindWidget(LabelName))
                if (UCanvasPanelSlot* LabelSlot = Cast<UCanvasPanelSlot>(Label->Slot)) LabelSlot->SetZOrder(2);
        return true;
    }
    bool AddOrganizeButtons(UWidgetBlueprint* BP)
    {
        UCanvasPanel* Root = Cast<UCanvasPanel>(BP->WidgetTree->RootWidget);
        if (!Root) return false;
        bool bChanged = false;
        const auto AddButton = [&](const TCHAR* Name, const TCHAR* LabelName, const TCHAR* Label, float X, float Width)
        {
            if (BP->WidgetTree->FindWidget(Name)) return;
            UButton* Button = Widget<UButton>(BP->WidgetTree, Name);
            At(Root, Button, X, 76, Width, 25);
            UTextBlock* Caption = Widget<UTextBlock>(BP->WidgetTree, LabelName);
            Caption->SetText(FText::FromString(Label));
            Caption->SetColorAndOpacity(Ink);
            FSlateFontInfo Font = Caption->GetFont(); Font.Size = 10; Caption->SetFont(Font);
            Button->AddChild(Caption);
            CastChecked<UButtonSlot>(Caption->Slot)->SetHorizontalAlignment(HAlign_Center);
            CastChecked<UButtonSlot>(Caption->Slot)->SetVerticalAlignment(VAlign_Center);
            bChanged = true;
        };
        AddButton(TEXT("ConsolidateButton"), TEXT("ConsolidateLabel"), TEXT("Consolidate stacks"), 194, 170);
        AddButton(TEXT("SortButton"), TEXT("SortLabel"), TEXT("Sort"), 376, 90);
        return bChanged;
    }
    UClass* Build(const TCHAR* Name, UClass* Parent, TFunction<void(UWidgetBlueprint*)> Construct,
        TFunction<void(UUserWidget*)> Configure = [](UUserWidget*) {},
        TFunction<bool(UWidgetBlueprint*)> Upgrade = [](UWidgetBlueprint*) { return false; })
    {
        const FString Path = FString(TEXT("/GridInventory/UI/")) + Name;
        if (FPackageName::DoesPackageExist(Path))
        {
            UWidgetBlueprint* Existing = LoadObject<UWidgetBlueprint>(nullptr, *(Path + TEXT(".") + Name));
            if (Existing && Upgrade(Existing))
            {
                RegisterWidgetNames(Existing);
                FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Existing);
                FKismetEditorUtilities::CompileBlueprint(Existing);
                if (Existing->Status == BS_Error) return nullptr;
                const FString Filename = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
                FSavePackageArgs Args;
                Args.TopLevelFlags = RF_Public | RF_Standalone;
                if (!UPackage::SavePackage(Existing->GetOutermost(), Existing, *Filename, Args)) return nullptr;
                UE_LOG(LogTemp, Display, TEXT("Added missing controls; preserved existing layout: %s"), *Path);
            }
            UE_LOG(LogTemp, Display, TEXT("Preserving existing designer asset: %s"), *Path);
            return Existing ? Existing->GeneratedClass : nullptr;
        }
        UPackage* Package = CreatePackage(*Path);
        UWidgetBlueprint* BP = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(Parent, Package,
            Name, BPTYPE_Normal, UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
        if (!BP) return nullptr;
        Construct(BP);
        Upgrade(BP);
        RegisterWidgetNames(BP);
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        FKismetEditorUtilities::CompileBlueprint(BP);
        if (BP->Status == BS_Error || !BP->GeneratedClass) return nullptr;
        Configure(CastChecked<UUserWidget>(BP->GeneratedClass->GetDefaultObject()));
        FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
        FAssetRegistryModule::AssetCreated(BP);
        const FString Filename = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Package, BP, *Filename, Args)) return nullptr;
        UE_LOG(LogTemp, Display, TEXT("Saved editable Widget Blueprint: %s"), *Path);
        return BP->GeneratedClass;
    }
}

UGridInventoryBuildUICommandlet::UGridInventoryBuildUICommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UGridInventoryBuildUICommandlet::Main(const FString& Params)
{
    using namespace GridInventoryUIBuilder;
    UClass* CellClass = Build(TEXT("WBP_InventoryCell"), UUserWidget::StaticClass(), [](UWidgetBlueprint* BP)
    {
        UCanvasPanel* Root = Widget<UCanvasPanel>(BP->WidgetTree, TEXT("CellRoot"));
        BP->WidgetTree->RootWidget = Root;
        UBorder* Cell = Widget<UBorder>(BP->WidgetTree, TEXT("CellBackground"));
        Cell->SetBrushColor(FLinearColor(0.11f, 0.14f, 0.175f));
        Fill(Root, Cell, 1);
    });
    UClass* ItemClass = Build(TEXT("WBP_InventoryItem"), UGridInventoryItemWidget::StaticClass(), [](UWidgetBlueprint* BP)
    {
        UWidgetTree* Tree = BP->WidgetTree;
        UCanvasPanel* Root = Widget<UCanvasPanel>(Tree, TEXT("ItemRoot"));
        BP->WidgetTree->RootWidget = Root;
        UBorder* Background = Widget<UBorder>(Tree, TEXT("ItemBackground"));
        Background->SetBrushColor(FLinearColor(0.09f, 0.32f, 0.28f));
        Background->SetVisibility(ESlateVisibility::HitTestInvisible);
        Fill(Root, Background, 2);
        UTextBlock* Name = Text(Tree, Root, TEXT("ItemName"), TEXT("Item"), 5, 5, 60, 20, 10);
        CastChecked<UCanvasPanelSlot>(Name->Slot)->SetAnchors(FAnchors(0, 0, 1, 0));
        CastChecked<UCanvasPanelSlot>(Name->Slot)->SetOffsets(FMargin(5, 5, 5, 20));
        Name->SetClipping(EWidgetClipping::ClipToBounds);
        UTextBlock* Quantity = Text(Tree, Root, TEXT("QuantityText"), TEXT("1"), 0, 0, 36, 18, 10, Accent);
        UCanvasPanelSlot* QSlot = CastChecked<UCanvasPanelSlot>(Quantity->Slot);
        QSlot->SetAnchors(FAnchors(1, 1));
        QSlot->SetAlignment(FVector2D(1, 1));
        QSlot->SetPosition(FVector2D(-5, -5));
        Quantity->SetJustification(ETextJustify::Right);
    }, [](UUserWidget*) {}, [](UWidgetBlueprint* BP) { return AddItemIcon(BP, false); });
    UClass* EquipmentClass = Build(TEXT("WBP_EquipmentSlot"), UGridEquipmentSlotWidget::StaticClass(), [](UWidgetBlueprint* BP)
    {
        UWidgetTree* Tree = BP->WidgetTree;
        UCanvasPanel* Root = Widget<UCanvasPanel>(Tree, TEXT("EquipmentRoot"));
        BP->WidgetTree->RootWidget = Root;
        UBorder* Outline = Widget<UBorder>(Tree, TEXT("SlotOutline"));
        Outline->SetBrushColor(FLinearColor(0.22f, 0.40f, 0.40f));
        Outline->SetVisibility(ESlateVisibility::HitTestInvisible);
        Fill(Root, Outline);
        UBorder* Background = Widget<UBorder>(Tree, TEXT("SlotBackground"));
        Background->SetBrushColor(Ink);
        Background->SetVisibility(ESlateVisibility::HitTestInvisible);
        Fill(Root, Background, 1);
        Text(Tree, Root, TEXT("SlotLabel"), TEXT("HEAD"), 10, 9, 105, 20, 10, Accent);
        Text(Tree, Root, TEXT("ItemName"), TEXT("Empty"), 10, 34, 105, 24, 13);
        UTextBlock* Quantity = Text(Tree, Root, TEXT("QuantityText"), TEXT(""), 10, 59, 105, 12, 9);
        Quantity->SetVisibility(ESlateVisibility::Collapsed);
    }, [](UUserWidget*) {}, [](UWidgetBlueprint* BP) { return AddItemIcon(BP, true); });
    if (!CellClass || !ItemClass || !EquipmentClass) return 1;
    UClass* PanelClass = Build(TEXT("WBP_InventoryPanel"), UGridInventoryPanelWidget::StaticClass(), [](UWidgetBlueprint* BP)
    {
        USizeBox* Size = Widget<USizeBox>(BP->WidgetTree, TEXT("GridSizeBox"));
        Size->SetWidthOverride(322);
        Size->SetHeightOverride(460);
        BP->WidgetTree->RootWidget = Size;
        Size->AddChild(Widget<UCanvasPanel>(BP->WidgetTree, TEXT("InventoryCanvas")));
    }, [CellClass, ItemClass](UUserWidget* CDO)
    {
        UGridInventoryPanelWidget* PanelWidget = CastChecked<UGridInventoryPanelWidget>(CDO);
        PanelWidget->CellWidgetClass = CellClass;
        PanelWidget->ItemWidgetClass = ItemClass;
        PanelWidget->CellSize = 46;
    });
    if (!PanelClass) return 1;

    // The part switches live in their own asset, independently of HUD window preferences.
    const FString ConfigPath = TEXT("/GridInventory/Data/DA_EquipmentConfig");
    UGridEquipmentConfig* Config = LoadObject<UGridEquipmentConfig>(nullptr, *(ConfigPath + TEXT(".DA_EquipmentConfig")), nullptr, LOAD_NoWarn);
    if (!Config)
    {
        UPackage* Package = CreatePackage(*ConfigPath);
        Config = NewObject<UGridEquipmentConfig>(Package, TEXT("DA_EquipmentConfig"), RF_Public | RF_Standalone);
        Config->EnabledParts.bEnableHeadSlot = true;
        Config->EnabledParts.bEnableBodySlot = true;
        Config->EnabledParts.bEnableFeetSlot = true;
        Config->EnabledParts.bEnableHandsSlot = true;
        Config->EnabledParts.bEnableWeaponSlot = true;
        FAssetRegistryModule::AssetCreated(Config);
        const FString Filename = FPackageName::LongPackageNameToFilename(ConfigPath, FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Package, Config, *Filename, Args)) return 1;
    }
    auto CloseButton = [](UWidgetTree* Tree, UCanvasPanel* Root, float X)
    {
        UButton* Button = Widget<UButton>(Tree, TEXT("CloseButton"));
        At(Root, Button, X, 18, 32, 30);
        UTextBlock* Label = Widget<UTextBlock>(Tree, TEXT("CloseLabel"));
        Label->SetText(FText::FromString(TEXT("X")));
        Label->SetColorAndOpacity(Ink);
        FSlateFontInfo Font = Label->GetFont(); Font.Size = 14; Label->SetFont(Font);
        Button->AddChild(Label);
        CastChecked<UButtonSlot>(Label->Slot)->SetHorizontalAlignment(HAlign_Center);
        CastChecked<UButtonSlot>(Label->Slot)->SetVerticalAlignment(VAlign_Center);
    };
    UClass* EquipmentWindowClass = Build(TEXT("WBP_EquipmentWindow"), UGridEquipmentWindowWidget::StaticClass(),
        [EquipmentClass, CloseButton](UWidgetBlueprint* BP)
    {
        UWidgetTree* Tree = BP->WidgetTree;
        UCanvasPanel* Root = Widget<UCanvasPanel>(Tree, TEXT("EquipmentLayout"));
        BP->WidgetTree->RootWidget = Root;
        Box(Tree, Root, TEXT("EquipmentBackground"), 0, 0, 660, 680, Panel);
        Text(Tree, Root, TEXT("WindowTitle"), TEXT("EQUIPMENT"), 24, 21, 400, 30, 18);
        CloseButton(Tree, Root, 608);
        Text(Tree, Root, TEXT("WindowSubtitle"), TEXT("Your character's active equipment slots"), 24, 56, 510, 20, 11, Muted);
        // Editable UMG shapes. The silhouette stays visible when any or all slots are disabled.
        const FLinearColor BodyColor(0.15f, 0.22f, 0.26f);
        Box(Tree, Root, TEXT("SilhouetteHead"), 292, 170, 64, 62, BodyColor);
        Box(Tree, Root, TEXT("SilhouetteNeck"), 312, 232, 24, 19, BodyColor);
        Box(Tree, Root, TEXT("SilhouetteTorso"), 267, 252, 114, 152, BodyColor);
        Box(Tree, Root, TEXT("SilhouetteLeftArm"), 221, 255, 28, 153, BodyColor)->SetRenderTransformAngle(24);
        Box(Tree, Root, TEXT("SilhouetteRightArm"), 399, 255, 28, 153, BodyColor)->SetRenderTransformAngle(-24);
        Box(Tree, Root, TEXT("SilhouetteLeftLeg"), 270, 416, 42, 140, BodyColor)->SetRenderTransformAngle(8);
        Box(Tree, Root, TEXT("SilhouetteRightLeg"), 338, 416, 42, 140, BodyColor)->SetRenderTransformAngle(-8);
        auto Part = [&](const TCHAR* Name, const TCHAR* Label, EGridEquipmentSlot Type, float X, float Y)
        {
            UGridEquipmentSlotWidget* Slot = NewObject<UGridEquipmentSlotWidget>(Tree, EquipmentClass, Name, RF_Transactional);
            Slot->bIsVariable = true;
            Slot->EquipmentSlot = Type;
            Slot->SlotTitle = FText::FromString(Label);
            At(Root, Slot, X, Y, 124, 72);
        };
        Part(TEXT("HeadSlot"), TEXT("HELMET / HEAD"), EGridEquipmentSlot::Head, 262, 90);
        Part(TEXT("BodySlot"), TEXT("ARMOR / BODY"), EGridEquipmentSlot::Body, 262, 262);
        Part(TEXT("WaistSlot"), TEXT("WAIST"), EGridEquipmentSlot::Waist, 262, 340);
        Part(TEXT("LegsSlot"), TEXT("LEGS"), EGridEquipmentSlot::Legs, 262, 432);
        Part(TEXT("FeetSlot"), TEXT("BOOTS / FEET"), EGridEquipmentSlot::Feet, 262, 568);
        Part(TEXT("ShouldersSlot"), TEXT("SHOULDERS"), EGridEquipmentSlot::Shoulders, 470, 182);
        Part(TEXT("ArmsSlot"), TEXT("ARMS"), EGridEquipmentSlot::Arms, 54, 182);
        Part(TEXT("WristsSlot"), TEXT("WRISTS"), EGridEquipmentSlot::Wrists, 54, 268);
        Part(TEXT("HandsSlot"), TEXT("GLOVES / HANDS"), EGridEquipmentSlot::Hands, 54, 354);
        Part(TEXT("AccessorySlot"), TEXT("ACCESSORY"), EGridEquipmentSlot::Accessory, 470, 440);
        Part(TEXT("RingSlot"), TEXT("RING"), EGridEquipmentSlot::Ring, 54, 440);
        Part(TEXT("NeckSlot"), TEXT("NECK"), EGridEquipmentSlot::Neck, 470, 90);
        Part(TEXT("WeaponSlot"), TEXT("WEAPON"), EGridEquipmentSlot::Weapon, 470, 354);
    }, [Config](UUserWidget* CDO)
    {
        CastChecked<UGridEquipmentWindowWidget>(CDO)->PreviewEquipmentConfig = Config;
    });
    UClass* InventoryWindowClass = Build(TEXT("WBP_InventoryWindow"), UGridInventoryBagWindowWidget::StaticClass(),
        [PanelClass, CellClass, ItemClass, CloseButton](UWidgetBlueprint* BP)
    {
        UWidgetTree* Tree = BP->WidgetTree;
        UCanvasPanel* Root = Widget<UCanvasPanel>(Tree, TEXT("InventoryLayout"));
        BP->WidgetTree->RootWidget = Root;
        Box(Tree, Root, TEXT("InventoryBackground"), 0, 0, 520, 680, Panel);
        Text(Tree, Root, TEXT("WindowTitle"), TEXT("INVENTORY"), 24, 21, 400, 30, 18);
        CloseButton(Tree, Root, 468);
        Text(Tree, Root, TEXT("WindowSubtitle"), TEXT("Drag to move   /   Shift + drop to split   /   R to rotate"), 24, 56, 480, 20, 11, Muted);
        UGridInventoryPanelWidget* Inventory = NewObject<UGridInventoryPanelWidget>(Tree, PanelClass, TEXT("InventoryPanel"), RF_Transactional);
        Inventory->bIsVariable = true;
        Inventory->CellSize = 50;
        Inventory->CellWidgetClass = CellClass;
        Inventory->ItemWidgetClass = ItemClass;
        At(Root, Inventory, 85, 106, 350, 500);
        Text(Tree, Root, TEXT("InventoryHelp"), TEXT("Double-click gear to equip. Right-click worn gear to return it."), 24, 633, 475, 26, 11, Accent);
    }, [](UUserWidget*) {}, [](UWidgetBlueprint* BP) { return AddOrganizeButtons(BP); });
    if (!EquipmentWindowClass || !InventoryWindowClass) return 1;
    UClass* ScreenClass = Build(TEXT("WBP_InventoryHUD"), UGridInventoryScreenWidget::StaticClass(),
        [EquipmentWindowClass, InventoryWindowClass, Config](UWidgetBlueprint* BP)
    {
        UWidgetTree* Tree = BP->WidgetTree;
        UScaleBox* Scale = Widget<UScaleBox>(Tree, TEXT("ResponsiveScale"));
        Scale->SetStretch(EStretch::ScaleToFit);
        BP->WidgetTree->RootWidget = Scale;
        USizeBox* DesignSize = Widget<USizeBox>(Tree, TEXT("DesignSize"));
        DesignSize->SetWidthOverride(1240);
        DesignSize->SetHeightOverride(820);
        Scale->AddChild(DesignSize);
        UCanvasPanel* Root = Widget<UCanvasPanel>(Tree, TEXT("HUDLayout"));
        DesignSize->AddChild(Root);
        Text(Tree, Root, TEXT("Title"), TEXT("CHARACTER  /  LOADOUT"), 24, 24, 650, 40, 24, Accent);
        Text(Tree, Root, TEXT("Subtitle"), TEXT("Inventory and equipment windows can be opened independently."), 24, 70, 1100, 20, 12, Muted);
        auto Toggle = [&](const TCHAR* Name, const TCHAR* Label, float X)
        {
            UButton* Button = Widget<UButton>(Tree, Name);
            At(Root, Button, X, 24, 160, 38);
            UTextBlock* TextWidget = NewObject<UTextBlock>(Tree);
            TextWidget->SetText(FText::FromString(Label));
            TextWidget->SetColorAndOpacity(Ink);
            FSlateFontInfo Font = TextWidget->GetFont(); Font.Size = 12; TextWidget->SetFont(Font);
            Button->AddChild(TextWidget);
        };
        Toggle(TEXT("EquipmentToggleButton"), TEXT("Equipment"), 868);
        Toggle(TEXT("InventoryToggleButton"), TEXT("Inventory"), 1052);
        UGridEquipmentWindowWidget* Equipment = NewObject<UGridEquipmentWindowWidget>(Tree, EquipmentWindowClass, TEXT("EquipmentWindow"), RF_Transactional);
        Equipment->bIsVariable = true;
        Equipment->PreviewEquipmentConfig = Config;
        At(Root, Equipment, 24, 104, 660, 680);
        UGridInventoryBagWindowWidget* Inventory = NewObject<UGridInventoryBagWindowWidget>(Tree, InventoryWindowClass, TEXT("InventoryWindow"), RF_Transactional);
        Inventory->bIsVariable = true;
        At(Root, Inventory, 700, 104, 520, 680);
        Text(Tree, Root, TEXT("StatusText"), TEXT("Ready"), 24, 794, 1180, 20, 11, Accent);
    }, [](UUserWidget* CDO)
    {
        CDO->SetIsFocusable(true);
        auto* Screen = CastChecked<UGridInventoryScreenWidget>(CDO);
        Screen->bStartInventoryOpen = true;
        Screen->bStartEquipmentOpen = true;
        Screen->bOpenEquipmentAndInventoryTogether = false;
    }, [](UWidgetBlueprint* BP)
    {
        bool bChanged = false;
        // Upgrade only the old generated labels. Preserve custom/localized captions.
        if (auto* Subtitle = Cast<UTextBlock>(BP->WidgetTree->FindWidget(TEXT("Subtitle"))))
            if (Subtitle->GetText().ToString() == TEXT("E: equipment     I: inventory     Windows can be opened independently."))
            {
                Subtitle->SetText(FText::FromString(TEXT("Inventory and equipment windows can be opened independently.")));
                bChanged = true;
            }
        for (const auto& Entry : { TPair<FName, FString>(TEXT("EquipmentToggleButton"), TEXT("Equipment")),
                                   TPair<FName, FString>(TEXT("InventoryToggleButton"), TEXT("Inventory")) })
            if (auto* Button = Cast<UButton>(BP->WidgetTree->FindWidget(Entry.Key)))
                if (auto* Caption = Cast<UTextBlock>(Button->GetContent()))
                    if (Caption->GetText().ToString() == Entry.Value + (Entry.Key == TEXT("EquipmentToggleButton") ? TEXT(" [E]") : TEXT(" [I]")))
                    {
                        Caption->SetText(FText::FromString(Entry.Value));
                        bChanged = true;
                    }
        return bChanged;
    });
    if (!ScreenClass) return 1;
    UE_LOG(LogTemp, Display, TEXT("GRID_UI_ASSETS PASS: seven editable Widget Blueprints and equipment checkbox configuration"));
    return 0;
}
