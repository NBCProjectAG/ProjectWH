#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHAbility_Dodge.generated.h"

class UAnimMontage;
class UGameplayEffect;
class UAbilityTask_PlayMontageAndWait;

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
	/** 몸 방향은 그대로 두고 회피 방향(몸 기준 앞·뒤·좌·우 중 가까운 쪽)의 루트 모션 몽타주를 튼다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeForwardMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeBackwardMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeLeftMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeRightMontage;

	/** 회피 몽타주가 끝나면 이어 트는 같은 방향의 급정지 몽타주. 이 구간은 무적·행동 잠금 없이 모습만 이어지고 이동·공격·점프·회피로 끊긴다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeForwardRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeBackwardRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeLeftRecoverMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	TObjectPtr<UAnimMontage> DodgeRightRecoverMontage;

	/** 회피 방향(Yaw)이 몸 정면에서 얼마나 돌았는지로 몽타주(bRecover면 급정지 몽타주)를 고른다 */
	UAnimMontage* GetDirectionalMontage(float DodgeYaw, float BodyYaw, bool bRecover) const;

	/** Time (s) into the dodge montage after which held movement input exits into locomotion */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float RunExitStartTime = 0.75f;

	/** Blend-out time (s) used when exiting the dodge into locomotion */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Dodge")
	float RunExitBlendTime = 0.25f;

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
