// WHQuickSlotHUDWidget.cpp

#include "WHQuickSlotHUDWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"

#include "WH/Item/Components/WHQuickSlotComponent.h"
#include "WH/Item/UI/WHQuickSlotMenuEntryWidget.h"
#include "WH/Item/Components/WHItemUseComponent.h"
#include "Animation/WidgetAnimation.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"

void UWHQuickSlotHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();

    if (MainItemIcon)
    {
        DefaultIconColor = MainItemIcon->GetColorAndOpacity();
    }

    if (APlayerController* PC = GetOwningPlayer())
    {
        QuickSlots = PC->FindComponentByClass<UWHQuickSlotComponent>();

        InventoryComponent =
          PC->PlayerState
           ? PC->PlayerState->FindComponentByClass<UGridInventoryComponent>()
             : nullptr;

        // 사용 금지 상태는 폰 ASC 태그로 판단 (부활·빙의 변경 시 다시 연결)
        PC->OnPossessedPawnChanged.AddUniqueDynamic(
            this, &ThisClass::HandlePossessedPawnChanged);
        BindOwnerAbilitySystem(PC->GetPawn());
    }

    if (QuickSlots)
    {
        QuickSlots->OnQuickSlotChanged.AddUniqueDynamic(
            this, &ThisClass::RefreshMainSlot);

        QuickSlots->OnSelectionMenuRequested.AddUniqueDynamic(
            this, &ThisClass::ToggleSelectionList);
    }
    
    if (InventoryComponent)
    {
    }

    if (SelectionList)
    {
        SelectionList->SetVisibility(ESlateVisibility::Collapsed);
        BindSelectionEntries();
    }
    
    if (OpenSelectionAnimation)
    {
        FWidgetAnimationDynamicEvent AnimationFinishedEvent;

        AnimationFinishedEvent.BindDynamic(
            this, &ThisClass::HandleCloseAnimationFinished);

        BindToAnimationFinished(
            OpenSelectionAnimation, AnimationFinishedEvent);
    }

    RefreshMainSlot();
}

void UWHQuickSlotHUDWidget::NativeDestruct()
{
    if (QuickSlots)
    {
        QuickSlots->OnQuickSlotChanged.RemoveDynamic(
            this, &ThisClass::RefreshMainSlot);

        QuickSlots->OnSelectionMenuRequested.RemoveDynamic(
            this, &ThisClass::ToggleSelectionList);
    }
    
    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.RemoveDynamic(
            this, &ThisClass::RefreshMainSlot);
    }
    
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(
            this, &ThisClass::HandlePossessedPawnChanged);
    }

    UnbindOwnerAbilitySystem();
    UnbindSelectionEntries();
    FinalizeCloseSelectionList();

    InventoryComponent = nullptr;

    Super::NativeDestruct();
}

void UWHQuickSlotHUDWidget::RefreshMainSlot()
{
    APlayerController* OwningPC = GetOwningPlayer();

    UGridInventoryComponent* ResolvedInventory =
        OwningPC && OwningPC->PlayerState
        ? OwningPC->PlayerState->FindComponentByClass<UGridInventoryComponent>()
        : nullptr;

    if (InventoryComponent != ResolvedInventory)
    {
        if (InventoryComponent)
        {
            InventoryComponent->OnInventoryChanged.RemoveDynamic(
                this, &ThisClass::RefreshMainSlot);
        }

        InventoryComponent = ResolvedInventory;
    }

    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.AddUniqueDynamic(
            this, &ThisClass::RefreshMainSlot);
    }
    
    if (MainItemIcon)
    {
        MainItemIcon->SetVisibility(ESlateVisibility::Collapsed);
    }

    if (MainQuantityText)
    {
        MainQuantityText->SetText(FText::GetEmpty());
    }

    MainBlockedTags.Reset();
    RefreshMainIconBlocked();

    if (!QuickSlots)
    {
        return;
    }

    const FName ItemId =
        QuickSlots->GetRegisteredItemId(QuickSlots->GetSelectedIndex());

    if (ItemId.IsNone())
    {
        return;
    }

    APlayerController* PC = GetOwningPlayer();

    if (!InventoryComponent)
    {
        return;
    }

    FGridItemDefinition Definition;

    if (!InventoryComponent->ResolveDefinition(ItemId, Definition))
    {
        return;
    }

    if (MainItemIcon)
    {
        MainItemIcon->SetBrushFromTexture(Definition.Icon.LoadSynchronous());
        MainItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    if (const FGameplayTagContainer* BlockedTags =
        UWHItemUseComponent::FindBlockedOwnerTags(InventoryComponent, ItemId))
    {
        MainBlockedTags = *BlockedTags;
    }
    RefreshMainIconBlocked();

    int32 TotalQuantity = 0;

    for (const FGridInventorySlot& Entry : InventoryComponent->GetSlotsView())
    {
        if (Entry.Item
            && !Entry.bDetached
            && Entry.EquippedSlot == EGridEquipmentSlot::None
            && Entry.Item->GetDefinitionId() == ItemId)
        {
            TotalQuantity += Entry.Item->GetQuantity();
        }
    }

    if (MainQuantityText)
    {
        MainQuantityText->SetText(FText::AsNumber(TotalQuantity));
    }
}

void UWHQuickSlotHUDWidget::ToggleSelectionList()
{
    UE_LOG(LogTemp, Warning,
    TEXT("[WHQuickSlotHUD] List=%s Animation=%s"),
    *GetNameSafe(SelectionList),
    *GetNameSafe(OpenSelectionAnimation));
    
    if (!SelectionList)
    {
        return;
    }

    if (bIsSelectionListOpen)
    {
        CloseSelectionList();
        return;
    }

    bIsSelectionListOpen = true;
    SelectionList->SetVisibility(ESlateVisibility::Visible);
    SelectionList->SetIsEnabled(true);

    // 열려 있는 동안 위젯 전체가 클릭을 받아 바깥 클릭으로 닫히게 한다
    SetVisibility(ESlateVisibility::Visible);

    if (OpenSelectionAnimation)
    {
        PlayAnimation(OpenSelectionAnimation);
    }

    if (APlayerController* PC = GetOwningPlayer())
    {
        // 다른 UI가 이미 커서를 관리 중이면 건드리지 않는다.
        if (!PC->bShowMouseCursor)
        {
            bOwnsMenuInputMode = true;
            PC->bShowMouseCursor = true;

            FInputModeGameAndUI InputMode;
            InputMode.SetHideCursorDuringCapture(false);
            PC->SetInputMode(InputMode);
        }
    }
}

void UWHQuickSlotHUDWidget::BindSelectionEntries()
{
    if (!SelectionList)
    {
        return;
    }

    for (int32 Index = 0; Index < SelectionList->GetChildrenCount(); ++Index)
    {
        UWHQuickSlotMenuEntryWidget* Entry =
            Cast<UWHQuickSlotMenuEntryWidget>(
                SelectionList->GetChildAt(Index));

        if (Entry)
        {
            Entry->OnEntrySelected.AddUniqueDynamic(
                this, &ThisClass::HandleMenuEntrySelected);
        }
    }
}

void UWHQuickSlotHUDWidget::UnbindSelectionEntries()
{
    if (!SelectionList)
    {
        return;
    }

    for (int32 Index = 0; Index < SelectionList->GetChildrenCount(); ++Index)
    {
        UWHQuickSlotMenuEntryWidget* Entry =
            Cast<UWHQuickSlotMenuEntryWidget>(
                SelectionList->GetChildAt(Index));

        if (Entry)
        {
            Entry->OnEntrySelected.RemoveDynamic(
                this, &ThisClass::HandleMenuEntrySelected);
        }
    }
}

void UWHQuickSlotHUDWidget::CloseSelectionList()
{
    if (!SelectionList || bIsClosingSelectionList)
    {
        return;
    }

    bIsSelectionListOpen = false;
    SelectionList->SetIsEnabled(false);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    if (OpenSelectionAnimation)
    {
        bIsClosingSelectionList = true;
        PlayAnimationReverse(OpenSelectionAnimation);
        return;
    }

    FinalizeCloseSelectionList();
}

void UWHQuickSlotHUDWidget::HandleMenuEntrySelected(
    const int32 SelectedIndex)
{
    CloseSelectionList();
}

void UWHQuickSlotHUDWidget::HandleCloseAnimationFinished()
{
    if (!bIsClosingSelectionList)
    {
        return;
    }

    FinalizeCloseSelectionList();
}

void UWHQuickSlotHUDWidget::FinalizeCloseSelectionList()
{
    bIsClosingSelectionList = false;
    bIsSelectionListOpen = false;

    if (SelectionList)
    {
        SelectionList->SetVisibility(ESlateVisibility::Collapsed);
        SelectionList->SetIsEnabled(true);
    }

    SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    if (bOwnsMenuInputMode)
    {
        if (APlayerController* PC = GetOwningPlayer())
        {
            PC->bShowMouseCursor = false;

            FInputModeGameOnly InputMode;
            PC->SetInputMode(InputMode);
        }

        bOwnsMenuInputMode = false;
    }
}

void UWHQuickSlotHUDWidget::HandlePossessedPawnChanged(
    APawn* OldPawn, APawn* NewPawn)
{
    BindOwnerAbilitySystem(NewPawn);
    RefreshMainIconBlocked();
}

void UWHQuickSlotHUDWidget::BindOwnerAbilitySystem(APawn* Pawn)
{
    UnbindOwnerAbilitySystem();

    UAbilitySystemComponent* ASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);

    if (!ASC)
    {
        return;
    }

    OwnerAbilitySystem = ASC;
    OwnerTagChangedHandle = ASC->RegisterGenericGameplayTagEvent().AddUObject(
        this, &ThisClass::HandleOwnerTagChanged);
}

void UWHQuickSlotHUDWidget::UnbindOwnerAbilitySystem()
{
    if (UAbilitySystemComponent* ASC = OwnerAbilitySystem.Get())
    {
        ASC->RegisterGenericGameplayTagEvent().Remove(OwnerTagChangedHandle);
    }

    OwnerAbilitySystem.Reset();
    OwnerTagChangedHandle.Reset();
}

void UWHQuickSlotHUDWidget::HandleOwnerTagChanged(
    const FGameplayTag Tag, int32 NewCount)
{
    if (Tag.MatchesAny(MainBlockedTags))
    {
        RefreshMainIconBlocked();
    }
}

void UWHQuickSlotHUDWidget::RefreshMainIconBlocked()
{
    if (!MainItemIcon)
    {
        return;
    }

    const UAbilitySystemComponent* ASC = OwnerAbilitySystem.Get();
    const bool bBlocked =
        ASC && ASC->HasAnyMatchingGameplayTags(MainBlockedTags);

    MainItemIcon->SetColorAndOpacity(
        bBlocked ? BlockedIconColor : DefaultIconColor);
}

FReply UWHQuickSlotHUDWidget::NativeOnMouseButtonDown(
    const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (bIsSelectionListOpen)
    {
        CloseSelectionList();
        return FReply::Handled();
    }

    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}