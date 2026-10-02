#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHAugmentSelectionWidget.generated.h"

class UButton;
class UTextBlock;
class USizeBox;
class UDataTable;
class UWHAugmentPresenter;

/** View: renders the three offered cards. Selection is not enabled in this display milestone. */
UCLASS()
class PROJECTWH_API UWHAugmentSelectionWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UWHAugmentSelectionWidget(const FObjectInitializer& ObjectInitializer);
    void ResetCards();
    void ShowCard(int32 Index, const FText& Name, const FText& Description);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // Must match the table configured on the character's augment component.
    UPROPERTY(EditDefaultsOnly, Category = "WH|Augment")
    TObjectPtr<UDataTable> AugmentDisplayTable;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> CardPanel_0;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> CardPanel_1;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<USizeBox> CardPanel_2;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> SelectButton_0;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> SelectButton_1;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> SelectButton_2;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentName_0;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentName_1;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentName_2;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentDescription_0;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentDescription_1;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AugmentDescription_2;

private:
    UPROPERTY(Transient)
    TObjectPtr<UWHAugmentPresenter> Presenter;
};
