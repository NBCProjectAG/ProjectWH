#pragma once

#include "CoreMinimal.h"
#include "WHGA_BossAttackBase.h"
#include "WHGA_SkullKnight_Charge.generated.h"

class AWHBossMonsterBase;
class UAbilityTask_ApplyRootMotionConstantForce;
class UGameplayEffect;
class UPrimitiveComponent;

/** 서버 전용 직선 돌진. 애니메이션/이펙트는 별도로 연결한다. */
UCLASS()
class PROJECTWH_API UWHGA_SkullKnight_Charge : public UWHGA_BossAttackBase
{
	GENERATED_BODY()

public:
	UWHGA_SkullKnight_Charge();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge")
	FName TargetKey = TEXT("TargetActor");
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge", meta = (ClampMin = "0"))
	float WindupSeconds = 0.7f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge", meta = (ClampMin = "1"))
	float ChargeSpeed = 1600.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge", meta = (ClampMin = "1"))
	float ChargeDistance = 1200.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge", meta = (ClampMin = "0"))
	float RecoverySeconds = 0.8f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge", meta = (ClampMin = "1"))
	float DamageRadius = 100.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

private:
	void UpdateAttack();
	void StartCharge();
	void SweepDamage();
	void StopChargeMovement();
	void Finish(bool bCancelled);
	UFUNCTION()
	void OnChargeFinished();
	UFUNCTION()
	void OnCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> MotionTask;
	TWeakObjectPtr<AWHBossMonsterBase> Boss;
	TWeakObjectPtr<AActor> AttackTarget;
	TSet<TWeakObjectPtr<AActor>> HitActors;
	FTimerHandle UpdateTimer;
	FVector PreviousLocation = FVector::ZeroVector;
	FVector ChargeDirection = FVector::ForwardVector;
	double PhaseEndTime = 0.0;
	bool bCharging = false;
	bool bRecovering = false;
	bool bChangedMovement = false;
	bool bSavedOrientToMovement = false;
	bool bSavedControllerDesiredRotation = false;
	bool bSavedUseControllerYaw = false;
	ECollisionResponse SavedPawnResponse = ECR_Block;
};