#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "WHGA_BossCharge.generated.h"

class AWHBossMonsterBase;

UCLASS()
class PROJECTWH_API UWHGA_BossCharge : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWHGA_BossCharge();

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
	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge")
	float ChargeSpeed = 50.f;

	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge")
	float ChargeDistance = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "Boss|Charge")
	float ChargeDamage = 10.f;

private:
	void MoveCharge();
	void ApplyChargeDamage(AActor* HitActor);

	TWeakObjectPtr<AWHBossMonsterBase> ChargingBoss;
	TWeakObjectPtr<AActor> ChargeTarget;
	FVector ChargeDirection = FVector::ZeroVector;
	float DistanceMoved = 0.f;
	float LastUpdateTime = 0.f;
	FTimerHandle ChargeTimerHandle;
};