#pragma once

#include "CoreMinimal.h"
#include "WHAbility_ProjectileSkill.h"
#include "WHAbility_Skill2.generated.h"

class AWHTargetActor_FieldGrid;
class AWHTargetReticle;
class AWHPersistentField;
struct FGameplayAbilityTargetDataHandle;

/**
 * UWHAbility_Skill2
 * Battlemage Skill 2 (Key 2): ground-targeted persistent fire field(s).
 * Player aims a grid of reticles (count scales with ProjectileCount, see AWHTargetActor_FieldGrid)
 * and confirms with the basic-attack button; fields are spawned directly at the confirmed spots —
 * no thrown projectile. Assign FieldClass/DamageEffectClass/TargetActorClass and
 * CooldownGameplayEffectClass (granting Cooldown.Skill2) in Blueprint.
 */
UCLASS()
class PROJECTWH_API UWHAbility_Skill2 : public UWHAbility_ProjectileSkill
{
	GENERATED_BODY()

public:
	UWHAbility_Skill2();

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

protected:
	/** Ground-targeting reticle actor to spawn (see AWHTargetActor_FieldGrid). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<AWHTargetActor_FieldGrid> TargetActorClass;

	/** Aim reticle per element (Fire, Ice, Cosmic ...). Missing element = the TargetActorClass's own reticle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TMap<FName, TSubclassOf<AWHTargetReticle>> ElementReticleClasses;

	/** Persistent field actor spawned at each confirmed grid location. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TSubclassOf<AWHPersistentField> FieldClass;

	/** Windup (magic circle) before each spawned field starts damaging. Overrides the field's own ActivationDelay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill", meta = (ClampMin = "0.0"))
	float FieldActivationDelay = 0.5f;

	/** Played on activation (e.g. raising the staff). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TObjectPtr<UAnimMontage> TargetingMontage;

	/** Follows TargetingMontage and loops for as long as the player aims. Needs a self-looping section. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TObjectPtr<UAnimMontage> TargetingLoopMontage;

	UFUNCTION()
	void OnTargetingMontageBlendOut();

	/** Played on confirm (e.g. slamming the staff down); the ability ends with it. Match FieldActivationDelay to its impact frame. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	TObjectPtr<UAnimMontage> ConfirmMontage;

	/** 조준 중 표정 (캐릭터 FaceExpressions 이름). 비우면 안 바꾼다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	FName AimFaceExpression;

	/** 확정 후 내려찍는 동안 표정. ConfirmMontage가 빠지기 시작하면(회수) 끈다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill")
	FName SlamFaceExpression;

	UFUNCTION()
	void OnConfirmMontageBlendOut();

	/** 서버: 이 스킬이 켠 표정을 맞춘다 (복제됨) */
	void SetSkillFace(bool bAim, bool bSlam);

	/** 조준 최대 시간. 지나면 지금 조준한 자리로 자동 확정한다 (0 = 제한 없음) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Skill", meta = (ClampMin = "0.0", Units = "s"))
	float MaxAimSeconds = 6.f;

	/** 조준 최대 시간 타이머 (확정하면 끈다) */
	UPROPERTY(Transient)
	TObjectPtr<class UAbilityTask_WaitDelay> MaxAimTask;

	/** 본인 클라이언트: 조준 최대 시간이 지나 확정 입력을 대신 넣는다 */
	UFUNCTION()
	void OnMaxAimTimeReached();

	UFUNCTION()
	void OnFieldTargetDataReady(const FGameplayAbilityTargetDataHandle& Data);

	UFUNCTION()
	void OnFieldTargetingCancelled(const FGameplayAbilityTargetDataHandle& Data);

	void SpawnFieldsFromTargetData(const FGameplayAbilityTargetDataHandle& Data);

	/** The augment tree's field override for the current tier, or FieldClass. */
	TSubclassOf<AWHPersistentField> GetFieldClassToSpawn() const;
};
