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
        if (ReturnToHubButton) InputMode.SetWidgetToFocus(ReturnToHubButton->TakeWidget());
        PC->SetInputMode(InputMode);
        PC->SetShowMouseCursor(true);
    }
}

namespace
{
    int64 GetRunStat(const FWHPlayerRunResultStruct& Player, EWHStatType Type)
    {
        const int32 Index = static_cast<int32>(Type);
        return Player.Stats.IsValidIndex(Index) ? Player.Stats[Index] : 0;
    }
}

void UWHRunResultWidget::SetResult(const FWHRunResultStruct& Result)
{
    if (StatsText)
    {
        FString Lines = FString::Printf(TEXT("도달 층 %d"), Result.FloorReached);
        for (const FWHPlayerRunResultStruct& Player : Result.Party)
        {
            const int64 Seconds = GetRunStat(Player, EWHStatType::PlaySeconds);
            Lines += FString::Printf(TEXT("\n\n%s  (%s)\n처치 %lld · 가한 피해 %lld · 받은 피해 %lld · 사망 %lld\n방 돌파 %lld · 증강 %d · 플레이 %lld:%02lld"),
                *Player.PlayerName, Player.Element.IsNone() ? TEXT("원소 없음") : *Player.Element.ToString(),
                GetRunStat(Player, EWHStatType::MonstersKilled), GetRunStat(Player, EWHStatType::DamageDealt),
                GetRunStat(Player, EWHStatType::DamageTaken), GetRunStat(Player, EWHStatType::Deaths),
                GetRunStat(Player, EWHStatType::RoomsCleared), Player.ChosenAugments.Num(), Seconds / 60, Seconds % 60);
        }
        StatsText->SetText(FText::FromString(Lines));
    }

    if (!OutcomeText) return;
    switch (Result.Outcome)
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
