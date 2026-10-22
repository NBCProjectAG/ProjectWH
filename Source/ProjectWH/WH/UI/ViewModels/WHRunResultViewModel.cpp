#include "WHRunResultViewModel.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Record/WHRecordTypes.h"

#define LOCTEXT_NAMESPACE "WHRunResult"

namespace
{
	int64 GetRunStat(const FWHPlayerRunResultStruct& Player, EWHStatType Type)
	{
		const int32 Index = static_cast<int32>(Type);
		return Player.Stats.IsValidIndex(Index) ? Player.Stats[Index] : 0;
	}
}

void UWHRunResultViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController)
	{
		ResultListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
			WHMessageTags::Record_ResultReady, this, &ThisClass::HandleResultReady);
	}
}

void UWHRunResultViewModel::Unbind()
{
	ResultListener.Unregister();
	Super::Unbind();
}

void UWHRunResultViewModel::HandleResultReady(FGameplayTag Channel, const FWHRecordResultReadyMessageStruct& Message)
{
	const FWHRunResultStruct& Result = Message.View.Result;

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
	UE_MVVM_SET_PROPERTY_VALUE(StatsText, FText::FromString(Lines));

	switch (Result.Outcome)
	{
	case EWHRecordOutcomeType::Cleared:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Cleared", "클리어"));
		break;
	case EWHRecordOutcomeType::Wiped:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Wiped", "전멸"));
		break;
	default:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Abandoned", "중단"));
		break;
	}

	UE_MVVM_SET_PROPERTY_VALUE(bReturnEnabled, true);
	SetVisible(true);
}

void UWHRunResultViewModel::ReturnToHub()
{
	if (!bReturnEnabled)
	{
		return;
	}
	UE_MVVM_SET_PROPERTY_VALUE(bReturnEnabled, false);

	const APlayerController* PC = GetController();
	UWHSessionSubsystem* Sessions = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
	if (Sessions)
	{
		Sessions->ReturnToHub();
	}
}

#undef LOCTEXT_NAMESPACE
