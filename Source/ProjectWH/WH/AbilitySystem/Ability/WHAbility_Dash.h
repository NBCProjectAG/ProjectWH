#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "WHAbility_Dash.generated.h"

class UAnimMontage;
class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_ApplyRootMotionConstantForce;
class UAbilityTask_WaitDelay;

/**
 * UWHAbility_Dash
 * Directional dash (Shift key): 누른 순간의 입력 방향으로 돌고, 바로 눕혀 날아가는 자세(Loop)로 DashDuration 동안 일정한 속도로 나아간 뒤
 * 제자리 착지(End)로 멈춘다. 이동 입력이 있으면 착지를 끊고 질주로 이어진다.
 * - 1번째 대쉬: Loop 동안 State.Dashing으로 다른 행동을 막고, End 동안은 State.DashRecovery.
 *   End 중 대쉬를 다시 누르면 End를 끊고 2번째 대쉬가 나간다 (최대 MaxDashCount).
 * - 2번째 대쉬: 처음부터 State.DashRecovery라 대쉬를 뺀 모든 입력으로 끊긴다.
 * - State.DashRecovery 동안 공격·회피·스킬은 막히지 않아 바로 발동하고(몽타주가 대쉬를 끊음), 이동·점프는 캐릭터가 대쉬를 취소한다.
 */
UCLASS()
class PROJECTWH_API UWHAbility_Dash : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_Dash();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 연속 대쉬 입력. 방향은 캐릭터가 입력에서 정한 값을 타겟 데이터로 서버에 보낸다 */
	virtual void InputPressed(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 발동 이벤트 데이터: 누른 순간의 대쉬 방향(Yaw). 로컬 예측 발동 RPC에 함께 실려 서버도 같은 방향으로 돈다 */
	static FGameplayEventData MakeActivationPayload(float DashYaw);

protected:
	/** 몸을 눕혀 날아가는 구간. 누르자마자 이 자세로 들어가 DashDuration 동안 나아간다 (이동은 DashDistance) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash")
	TObjectPtr<UAnimMontage> DashLoopMontage;

	/** 착지 구간 (제자리). 이 구간은 이동·다른 행동·다음 대쉬로 끊을 수 있어, 이동 입력이 있으면 바로 질주로 이어진다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash")
	TObjectPtr<UAnimMontage> DashEndMontage;

	/** 착지 몽타주 시작 시간(초). 점프 착지 모션의 발 닿는 지점부터 쓴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash", meta = (ClampMin = "0"))
	float DashEndStartTime = 0.2f;

	/** 날아가는 시간(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash", meta = (ClampMin = "0.05"))
	float DashDuration = 0.3f;

	/** DashDuration 동안 일정한 속도로 나아가는 거리(cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash", meta = (ClampMin = "0"))
	float DashDistance = 540.0f;

	/** 한 번 발동으로 이어서 나갈 수 있는 대쉬 수 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dash", meta = (ClampMin = "1"))
	int32 MaxDashCount = 2;

	UFUNCTION()
	void OnPhaseFinished();

private:
	enum class EDashPhase : uint8 { Loop, End };

	void StartDash(float DashYaw);
	void PlayPhase(EDashPhase NewPhase);
	void OnServerDashTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);
	void SetPhaseTag(const FGameplayTag& Tag, bool bAdd);

	int32 DashCount = 0;
	EDashPhase Phase = EDashPhase::Loop;

	/** 다음 몽타주가 이전 몽타주를 끊을 때 생기는 중단 알림은 어빌리티 종료가 아니다 */
	bool bChainingPhase = false;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> PhaseTask;

	UPROPERTY()
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> ForceTask;

	/** 날아가는 구간을 DashDuration에 끝낸다 (몽타주 길이와 무관) */
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitDelay> LoopTimerTask;

	void StopForce();

	FDelegateHandle DashTargetDataHandle;

	virtual void OnMontageInterrupted() override;
};
