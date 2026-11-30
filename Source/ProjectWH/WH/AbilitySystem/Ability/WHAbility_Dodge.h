#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHAbility_Dodge.generated.h"

class UAnimMontage;
class UGameplayEffect;
class UAbilityTask_PlayMontageAndWait;
class UWHMotionData;

/**
 * UWHAbility_Dodge
 * Dodge roll & Perfect Dodge (RMB):
 * - Grants temporary invulnerability during roll (State.Buff.Invulnerable)
 * - Perfect Dodge: damage blocked while dodging (AWHCharacter::OnDamageDodged sends AttackDodgedEventTag, WH Combat settings)
 *   applies PerfectDodgeBuffClass once per dodge
 */
UCLASS()
class PROJECTWH_API UWHAbility_Dodge : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_Dodge();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 발동 이벤트 데이터: 누른 순간 회피할 방향(Yaw). 로컬 예측 발동 RPC에 함께 실려 서버도 같은 몽타주를 고른다 */
	static FGameplayEventData MakeActivationPayload(float DodgeYaw);

protected:
	/**
	 * 몸 방향은 그대로 두고 회피 방향(몸 기준 앞·뒤·좌·우 중 가까운 쪽)의 루트 모션 몽타주를 고른다 (bRecover면 급정지 몽타주).
	 * 몽타주·끊기 시간은 영웅마다 다르므로 캐릭터의 MotionData(UWHMotionData)에서 읽는다.
	 */
	static UAnimMontage* GetDirectionalMontage(const UWHMotionData& Motion, float DodgeYaw, float BodyYaw, bool bRecover);

	/** 락온 중 구르기 몽타주 (몸은 대상을 보고 있다). 앞 ±45°, 좌우 ~135°, 그 뒤는 왼뒤·오른뒤 */
	static UAnimMontage* GetRollMontage(const UWHMotionData& Motion, float DodgeYaw, float BodyYaw);

	/** Buff effect applied to player upon successful Perfect Dodge */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TSubclassOf<UGameplayEffect> PerfectDodgeBuffClass;

	/** Server: damage was blocked during this dodge */
	UFUNCTION()
	void OnAttackDodged(FGameplayEventData Payload);

	/** Triggered when perfect dodge conditions are met */
	virtual void ApplyPerfectDodgeReward();

	/** Locally controlled only: ends the dodge early into locomotion while movement input is held */
	void CheckRunExit();

	/** 회피 몽타주가 끝나는 순간 State.Dodging을 떼고 급정지 몽타주로 넘어간다 */
	UFUNCTION()
	void OnDodgeBlendOut();

	/** 서버와 본인 클라이언트가 각자 어빌리티를 돌리므로 복제하지 않는 루즈 태그로 붙인다 (급정지 구간엔 뗀다) */
	void SetDodgingTag(bool bAdd);

	FTimerHandle RunExitTimerHandle;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	UPROPERTY()
	TObjectPtr<UAnimMontage> RecoverMontage;
};
