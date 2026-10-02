#include "WHAugmentSelectionWidget.h"
#include "WHAugmentPresenter.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/DataTable.h"
#include "UObject/ConstructorHelpers.h"

UWHAugmentSelectionWidget::UWHAugmentSelectionWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UDataTable> DefaultTable(
        TEXT("/Game/WH/AbilitySystem/Augment/BattleMage/DT_WHAugmentNodes_BattleMage"));
    AugmentDisplayTable = DefaultTable.Object;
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
}

void UWHAugmentSelectionWidget::ShowCard(int32 Index, const FText& Name, const FText& Description)
{
    if (Index < 0 || Index >= 3) return;
    USizeBox* Panels[] = { CardPanel_0, CardPanel_1, CardPanel_2 };
    UTextBlock* Names[] = { AugmentName_0, AugmentName_1, AugmentName_2 };
    UTextBlock* Descriptions[] = { AugmentDescription_0, AugmentDescription_1, AugmentDescription_2 };
    if (Names[Index]) Names[Index]->SetText(Name);
    if (Descriptions[Index]) Descriptions[Index]->SetText(Description);
    if (Panels[Index]) Panels[Index]->SetVisibility(ESlateVisibility::Visible);
    // Display only: do not intercept gameplay input.
    SetVisibility(ESlateVisibility::HitTestInvisible);
}
