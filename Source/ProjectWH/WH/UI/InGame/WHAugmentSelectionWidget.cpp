#include "WHAugmentSelectionWidget.h"
#include "WHAugmentPresenter.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/DataTable.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

UWHAugmentSelectionWidget::UWHAugmentSelectionWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UDataTable> DefaultTable(
        TEXT("/Game/WH/AbilitySystem/Augment/BattleMage/DT_WHAugmentNodes_BattleMage"));
    AugmentDisplayTable = DefaultTable.Object;
}

void UWHAugmentSelectionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (SelectButton_0) SelectButton_0->OnClicked.AddDynamic(this, &ThisClass::HandleSelect0);
    if (SelectButton_1) SelectButton_1->OnClicked.AddDynamic(this, &ThisClass::HandleSelect1);
    if (SelectButton_2) SelectButton_2->OnClicked.AddDynamic(this, &ThisClass::HandleSelect2);
}

void UWHAugmentSelectionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ResetCards();
    if (!Presenter)
    {
        Presenter = NewObject<UWHAugmentPresenter>(this);
    }
    Presenter->Initialize(this, GetOwningPlayer(), AugmentDisplayTable);
}

void UWHAugmentSelectionWidget::NativeDestruct()
{
    if (Presenter)
    {
        Presenter->Shutdown();
    }
    Super::NativeDestruct();
}

void UWHAugmentSelectionWidget::ResetCards()
{
    USizeBox* Panels[] = { CardPanel_0, CardPanel_1, CardPanel_2 };
    UButton* Buttons[] = { SelectButton_0, SelectButton_1, SelectButton_2 };
    UTextBlock* Names[] = { AugmentName_0, AugmentName_1, AugmentName_2 };
    UTextBlock* Descriptions[] = { AugmentDescription_0, AugmentDescription_1, AugmentDescription_2 };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (Panels[Index]) Panels[Index]->SetVisibility(ESlateVisibility::Collapsed);
        if (Buttons[Index]) Buttons[Index]->SetIsEnabled(false);
        if (Names[Index]) Names[Index]->SetText(FText::GetEmpty());
        if (Descriptions[Index]) Descriptions[Index]->SetText(FText::GetEmpty());
    }
    SetVisibility(ESlateVisibility::Collapsed);
    ReleaseInput();
}

void UWHAugmentSelectionWidget::ShowCard(int32 Index, const FText& Name, const FText& Description)
{
    if (Index < 0 || Index >= 3) return;
    USizeBox* Panels[] = { CardPanel_0, CardPanel_1, CardPanel_2 };
    UButton* Buttons[] = { SelectButton_0, SelectButton_1, SelectButton_2 };
    UTextBlock* Names[] = { AugmentName_0, AugmentName_1, AugmentName_2 };
    UTextBlock* Descriptions[] = { AugmentDescription_0, AugmentDescription_1, AugmentDescription_2 };
    if (Names[Index]) Names[Index]->SetText(Name);
    if (Descriptions[Index]) Descriptions[Index]->SetText(Description);
    if (Panels[Index]) Panels[Index]->SetVisibility(ESlateVisibility::Visible);
    if (Buttons[Index]) Buttons[Index]->SetIsEnabled(true);
    // Only the cards take clicks; empty space around them stays click-through.
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    CaptureInput();
}

void UWHAugmentSelectionWidget::HandleSelect0() { if (Presenter) Presenter->HandleCardClicked(0); }
void UWHAugmentSelectionWidget::HandleSelect1() { if (Presenter) Presenter->HandleCardClicked(1); }
void UWHAugmentSelectionWidget::HandleSelect2() { if (Presenter) Presenter->HandleCardClicked(2); }

void UWHAugmentSelectionWidget::CaptureInput()
{
    APlayerController* PC = GetOwningPlayer();
    // Leave the cursor alone if another UI (inventory, quick slot menu) already manages it.
    if (bOwnsInputMode || !PC || PC->bShowMouseCursor) return;
    bOwnsInputMode = true;
    PC->bShowMouseCursor = true;
    FInputModeGameAndUI InputMode;
    InputMode.SetHideCursorDuringCapture(false);
    PC->SetInputMode(InputMode);
}

void UWHAugmentSelectionWidget::ReleaseInput()
{
    if (!bOwnsInputMode) return;
    bOwnsInputMode = false;
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->bShowMouseCursor = false;
        PC->SetInputMode(FInputModeGameOnly());
    }
}
