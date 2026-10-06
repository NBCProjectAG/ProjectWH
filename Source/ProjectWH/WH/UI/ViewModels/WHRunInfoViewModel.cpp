#include "WHRunInfoViewModel.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Core/Message/WHMessageTags.h"

#define LOCTEXT_NAMESPACE "WHRunInfo"

void UWHRunInfoViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController && UGameplayMessageSubsystem::HasInstance(InController))
	{
		PayloadListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
			WHMessageTags::Run_PayloadUpdated, this, &ThisClass::HandlePayloadUpdated);
	}
	Refresh();
}

void UWHRunInfoViewModel::Unbind()
{
	PayloadListener.Unregister();
	if (APlayerController* PC = GetController())
	{
		PC->GetWorldTimerManager().ClearTimer(CountdownTimer);
	}
	Super::Unbind();
}

void UWHRunInfoViewModel::HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload)
{
	Refresh();
}

void UWHRunInfoViewModel::Refresh()
{
	APlayerController* PC = GetController();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AWHGameState* GameState = World ? World->GetGameState<AWHGameState>() : nullptr;
	const UWHRunStateManagerComponent* RunState = GameState ? GameState->GetRunStateManagerComponent() : nullptr;

	// 허브처럼 런 상태가 없는 맵: 기본값
	const FWHRunPhaseStateDataStruct StateData = RunState ? RunState->GetCurrentPhaseStateData() : FWHRunPhaseStateDataStruct();
	const FWHRunPhasePayloadStruct& Payload = StateData.Payload;

	const int32 NewFloor = GameState ? GameState->GetCurrentFloor() : 0;
	if (UE_MVVM_SET_PROPERTY_VALUE(Floor, NewFloor) || FloorText.IsEmpty())
	{
		UE_MVVM_SET_PROPERTY_VALUE(FloorText, FText::Format(LOCTEXT("Floor", "{0}층"), NewFloor));
	}
	UE_MVVM_SET_PROPERTY_VALUE(FloorVisibility, NewFloor > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(Phase, StateData.PhaseType);
	UE_MVVM_SET_PROPERTY_VALUE(bPortalOpen, Payload.bPortalOpen);
	UE_MVVM_SET_PROPERTY_VALUE(bVoteInProgress, Payload.bVoteInProgress);
	UE_MVVM_SET_PROPERTY_VALUE(bCollapsing, Payload.bCollapsing);

	PhaseEndTimeSeconds = Payload.PhaseEndTimeSeconds;
	RoomAdvanceEndTimeSeconds = Payload.RoomAdvanceEndTimeSeconds;
	UpdateCountdowns();
	UpdateTimerText();

	if (PC && (PhaseEndTimeSeconds >= 0.f || RoomAdvanceEndTimeSeconds >= 0.f))
	{
		if (!PC->GetWorldTimerManager().IsTimerActive(CountdownTimer))
		{
			PC->GetWorldTimerManager().SetTimer(CountdownTimer, this, &ThisClass::UpdateCountdowns, 0.2f, true);
		}
	}
}

void UWHRunInfoViewModel::UpdateCountdowns()
{
	const double Now = GetServerTimeSeconds();
	auto ToSeconds = [Now](float EndTime) { return EndTime >= 0.f ? FMath::Max(0, FMath::CeilToInt(EndTime - Now)) : -1; };

	const int32 NewPhaseSeconds = ToSeconds(PhaseEndTimeSeconds);
	const int32 NewRoomSeconds = ToSeconds(RoomAdvanceEndTimeSeconds);
	const bool bChanged = UE_MVVM_SET_PROPERTY_VALUE(PhaseRemainingSeconds, NewPhaseSeconds)
		| UE_MVVM_SET_PROPERTY_VALUE(RoomAdvanceRemainingSeconds, NewRoomSeconds);
	if (bChanged)
	{
		UpdateTimerText();
	}

	// 둘 다 끝났으면 타이머 정지 (다음 페이로드가 오면 다시 시작)
	if (NewPhaseSeconds <= 0 && NewRoomSeconds <= 0)
	{
		if (APlayerController* PC = GetController())
		{
			PC->GetWorldTimerManager().ClearTimer(CountdownTimer);
		}
	}
}

void UWHRunInfoViewModel::UpdateTimerText()
{
	FText NewText;
	if (RoomAdvanceRemainingSeconds > 0)
	{
		NewText = FText::Format(LOCTEXT("RoomAdvance", "다음 방까지 {0}초"), RoomAdvanceRemainingSeconds);
	}
	else if (PhaseRemainingSeconds >= 0)
	{
		const FText Clock = FText::FromString(FString::Printf(TEXT("%d:%02d"), PhaseRemainingSeconds / 60, PhaseRemainingSeconds % 60));
		NewText = bCollapsing
			? FText::Format(LOCTEXT("Collapse", "붕괴까지 {0}"), Clock)
			: FText::Format(LOCTEXT("PhaseTime", "남은 시간 {0}"), Clock);
	}

	UE_MVVM_SET_PROPERTY_VALUE(TimerText, NewText);
	UE_MVVM_SET_PROPERTY_VALUE(TimerVisibility, NewText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

#undef LOCTEXT_NAMESPACE
