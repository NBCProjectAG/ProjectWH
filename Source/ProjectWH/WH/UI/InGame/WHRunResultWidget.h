#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHRunResultWidget.generated.h"

class UButton;
class UTextBlock;

/** Run end screen: shows the outcome and this run's stats, and sends the player back to the hub. */
UCLASS()
class PROJECTWH_API UWHRunResultWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetResult(const FWHRunResultStruct& Result);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> OutcomeText;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> StatsText;
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> ReturnToHubButton;

private:
    UFUNCTION()
    void HandleReturnToHubClicked();
};
