#include "WHRunResultWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Session/WHSessionSubsystem.h"

void UWHRunResultWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (ReturnToHubButton) ReturnToHubButton->OnClicked.AddDynamic(this, &ThisClass::HandleReturnToHubClicked);
}

void UWHRunResultWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (APlayerController* PC = GetOwningPlayer())
    {
        FInputModeUIOnly InputMode;
        InputMode.SetWidgetToFocus(TakeWidget());
        PC->SetInputMode(InputMode);
        PC->SetShowMouseCursor(true);
    }
}

void UWHRunResultWidget::SetOutcome(EWHRecordOutcomeType Outcome)
{
    if (!OutcomeText) return;
    switch (Outcome)
    {
    case EWHRecordOutcomeType::Cleared:
        OutcomeText->SetText(NSLOCTEXT("WHRunResult", "Cleared", "클리어"));
        break;
    case EWHRecordOutcomeType::Wiped:
        OutcomeText->SetText(NSLOCTEXT("WHRunResult", "Wiped", "전멸"));
        break;
    default:
        OutcomeText->SetText(NSLOCTEXT("WHRunResult", "Abandoned", "중단"));
        break;
    }
}

void UWHRunResultWidget::HandleReturnToHubClicked()
{
    ReturnToHubButton->SetIsEnabled(false);
    if (UWHSessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr)
    {
        Sessions->ReturnToHub();
    }
}
