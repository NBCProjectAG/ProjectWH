#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "GameplayTagContainer.h"
#include "WHAbility_BasicAttack.generated.h"

class UAnimMontage;
class UGameplayEffect;
class AWHProjectile;
class UAbilityTask_PlayMontageAndWait;
class AWHCharacter;

/**
 * UWHAbility_BasicAttack
 * Battlemage basic attack ability:
 * - Automatically branches into melee staff strike or ranged energy bolt based on target distance
 * - Triggers parry counter if target is in telegraph window (State.Monster.Telegraph.Parryable)
 */
UCLASS()
class PROJECTWH_API UWHAbility_BasicAttack : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_BasicAttack();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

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

	/** Character 앞(AttackFacingYaw 방향) Range 안의 적. 누르는 순간 클라이언트가 CDO로 근접/원거리를 정할 때도 쓴다 */
	bool FindMeleeTarget(const AWHCharacter* Character, FHitResult& OutHitResult, float Range) const;

	float GetMeleeTriggerRange() const { return MeleeTriggerRange; }

	/**
	 * 발동 이벤트 데이터: 누른 순간의 조준 방향(타겟 데이터)과 근접 여부·이어갈 타(EventMagnitude = 근접 1/0 + 2 × 타).
	 * 로컬 예측 발동 시 서버 발동 RPC에 함께 실려 가므로 서버가 같은 값으로 콤보를 시작한다.
	 */
	static FGameplayEventData MakeActivationPayload(float FacingYaw, bool bMelee, int32 ResumeStep = 0);

	/** 후딜에서 끊긴 콤보를 이어갈 타. 끊고 ComboResumeSeconds 안이고 근접/원거리가 같으면 다음 타, 아니면 0 */
	int32 GetResumeComboStep(bool bMelee) const;

protected:
	/** 서버: 클라이언트가 근접이라고 보낸 1타를 받아들이는 사거리 여유(cm). 지연으로 적 위치가 조금 달라도 통과시킨다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float MeleeValidationTolerance = 150.0f;

	/** Maximum distance to treat as a melee attack (in cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	float MeleeRange = 170.0f;

	/** 1타를 근접으로 시작하는 거리(cm). MeleeRange보다 짧게 둬서 바짝 붙었을 때만 근접이 나가게 한다 (맞는 거리는 MeleeRange) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float MeleeTriggerRange = 50.0f;

	/** Radius of the melee sphere sweep (in cm) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	float MeleeRadius = 60.0f;

	/** 근접 콤보 몽타주(타 순서). 각 몽타주에 타격 노티파이와, 다음 타가 아니면 콤보 창 노티파이를 둔다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TArray<TObjectPtr<UAnimMontage>> MeleeComboMontages;

	/** 원거리 콤보 몽타주(발 순서). 노티파이 규칙은 근접과 같다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TArray<TObjectPtr<UAnimMontage>> RangedComboMontages;

	/** 원거리 콤보: 이전 발이 시작되고 이 시간(초)이 지나야 다음 발로 넘어간다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float RangedComboInterval = 0.5f;

	/** 후딜에서 이동 등으로 끊은 뒤 이 시간(초) 안에 다시 누르면 1타가 아니라 다음 타부터 이어진다 (끊고 연타가 콤보보다 빨라지지 않게) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack", meta = (ClampMin = "0.0", Units = "s"))
	float ComboResumeSeconds = 1.0f;

	/** Projectile class spawned during ranged attack */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TSubclassOf<AWHProjectile> ProjectileClass;

	/** 원소별 원거리 투사체 (키 = PlayerState 시작 원소 이름: Fire / Ice / Cosmic). 없으면 ProjectileClass */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Attack")
	TMap<FName, TSubclassOf<AWHProjectile>> ElementProjectileClasses;

	/** Gameplay Effect applying base damage (e.g. GE_WHBasicDamage) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** 타격 표(DT_WHDamage) 줄: 근접 기본 공격. 원거리는 투사체 BP의 DamageId */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	FName MeleeDamageId;

	/** 근접 콤보 타마다 다른 타격 표 줄 ([0] = 1타). 비었거나 없는 타는 MeleeDamageId (예: 마지막 타만 다른 맞는 소리) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TArray<FName> MeleeComboDamageIds;

	/** Gameplay Effect applying stagger/groggy to boss upon successful parry */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	TSubclassOf<UGameplayEffect> StaggerEffectClass;

	/** Tag identifying an enemy attack that is parryable */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	FGameplayTag ParryTelegraphTag;

	/** Checks if an enemy exists within melee range along the camera aim direction */
	virtual bool CheckMeleeTarget(FHitResult& OutHitResult) const;

	/** Fires the ranged bolt or applies the melee hit (re-checked at this moment). Runs once per activation. */
	void PerformAttack();

	/** Event.Ability.LaunchProjectile / Event.Ability.MeleeHit from the montage's notify */
	UFUNCTION()
	void OnAttackEvent(FGameplayEventData Payload);

	UFUNCTION()
	void OnNoMontageWindupFinished();

	virtual void OnMontageCompleted() override;
	virtual void OnMontageInterrupted() override;

	/** 현재 타(ComboIndex)의 몽타주를 재생하고 타격·다음 타 입력을 기다린다 */
	void PlayComboStep();

	/** Event.Ability.ComboWindow: 이때부터 다음 타로 넘어갈 수 있다 (먼저 누른 입력도 여기서 처리) */
	UFUNCTION()
	void OnComboWindowEvent(FGameplayEventData Payload);

	/** 다음 타 입력(누른 순간의 방향 포함). 로컬은 InputPressed에서, 서버는 클라이언트가 보낸 타겟 데이터로 들어온다 */
	void HandleComboInput(float FacingYaw);

	void OnServerComboTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);

	UFUNCTION()
	void OpenComboWindow();

	/** Event.Ability.MoveCancelWindow: 이때부터 후딜(State.AttackRecovery)이라 이동 입력으로 공격이 끊긴다 */
	UFUNCTION()
	void OnMoveCancelWindowEvent(FGameplayEventData Payload);

	/** Event.Ability.SkillCancelWindow: 이때부터 스킬 입력으로 공격이 끊긴다 (State.AttackCancel.Skill) */
	UFUNCTION()
	void OnSkillCancelWindowEvent(FGameplayEventData Payload);

	/** 캔슬 구간 태그(State.AttackRecovery / State.AttackCancel.Skill)를 붙이거나 뗀다 */
	void SetWindowTag(const TCHAR* TagName, bool bAdd);
	void ClearWindowTags();

	void AdvanceCombo();

	/** 이어가는 원거리 타: 끊긴 타가 시작되고 RangedComboInterval이 지난 뒤 재생한다 */
	UFUNCTION()
	void OnResumeIntervalFinished();

	/** Executes melee physical strike and evaluates parry */
	virtual void PerformMeleeAttack(const FHitResult& HitResult);

	/** Executes ranged magic energy bolt attack */
	virtual void PerformRangedAttack();

	/** Applies damage GE to the target with appropriate combat tags */
	virtual void ApplyDamageToTarget(AActor* TargetActor, const FGameplayTag& DamageTypeTag);

private:
	/** Melee or ranged, decided at activation */
	bool bIsMeleeAttack = false;

	bool bAttackPerformed = false;

	const TArray<TObjectPtr<UAnimMontage>>& GetComboMontages() const { return bIsMeleeAttack ? MeleeComboMontages : RangedComboMontages; }

	int32 ComboIndex = 0;
	float ComboStepStartTime = 0.f;
	bool bComboWindowOpen = false;
	bool bComboInputBuffered = false;

	/** 후딜에서 끊긴 콤보: 이어갈 타, 근접 여부, 끊긴 타의 시작 시각, 이어갈 수 있는 마감 시각(-1 = 없음) */
	int32 ResumeComboIndex = 0;
	bool bResumeMelee = false;
	float ResumeStepStartTime = 0.f;
	float ResumeDeadline = -1.f;

	/** 다음 타 몽타주가 이전 몽타주를 끊을 때 생기는 중단 알림은 어빌리티 종료가 아니다 */
	bool bChainingCombo = false;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> ComboMontageTask;

	FDelegateHandle ComboTargetDataHandle;
};
