#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "Components/SlateWrapperTypes.h"
#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WHRunInfoViewModel.generated.h"

/**
 * 런 진행 정보: 층, 런 단계, 화톳불 남은 시간, 다음 방 이동 카운트다운, 포탈 투표. (전역 이름 "RunInfo")
 * GameState의 런 상태(복제)가 바뀔 때 발행되는 Message.Run.PayloadUpdated로 갱신한다.
 * 남은 초 숫자는 카운트다운이 있을 때만 짧은 타이머로 갱신.
 */
UCLASS()
class PROJECTWH_API UWHRunInfoViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

protected:
	/** 1부터. 0이면 런 전(허브 등) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 Floor = 0;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	EWHRunPhaseType Phase = EWHRunPhaseType::None;

	/** 화톳불 방 남은 초 (붕괴 중이면 붕괴 끝까지). -1이면 타이머 없음 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 PhaseRemainingSeconds = -1;

	/** 다음 방 이동 카운트다운 남은 초. -1이면 없음 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 RoomAdvanceRemainingSeconds = -1;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bPortalOpen = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bVoteInProgress = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCollapsing = false;

	/** "3층". 런 밖(허브)에서는 FloorVisibility = Collapsed */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText FloorText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility FloorVisibility = ESlateVisibility::Collapsed;

	/** "남은 시간 4:59" / "붕괴까지 3초" / "다음 방까지 5초". 표시할 게 없으면 TimerVisibility = Collapsed */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText TimerText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility TimerVisibility = ESlateVisibility::Collapsed;

private:
	void HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload);
	void Refresh();
	void UpdateCountdowns();
	void UpdateTimerText();

	float PhaseEndTimeSeconds = -1.f;
	float RoomAdvanceEndTimeSeconds = -1.f;
	FGameplayMessageListenerHandle PayloadListener;
	FTimerHandle CountdownTimer;
};
