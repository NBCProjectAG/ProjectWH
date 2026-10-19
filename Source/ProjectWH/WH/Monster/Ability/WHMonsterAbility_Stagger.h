#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHMonsterAbility_Stagger.generated.h"

class UBrainComponent;

/**
 * UWHMonsterAbility_Stagger
 * 몬스터 경직 반응. State.Debuff.Staggered가 붙으면 발동하고 빠지면 끝난다 (서버 전용).
 * 경직을 거는 쪽은 경직 GE만 붙인다 (FWHCombatStatics::ApplyStagger). 시간은 그 GE의 지속시간.
 * 하던 공격·방어를 끊고 AI와 이동을 멈춘 뒤 상체 반응을 틀고, 끝나면 AI를 다시 켠다.
 */
UCLASS()
class PROJECTWH_API UWHMonsterAbility_Stagger : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWHMonsterAbility_Stagger();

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

private:
	// 경직 때문에 멈춘 AI (끝날 때 이것만 다시 켠다)
	TWeakObjectPtr<UBrainComponent> StoppedBrain;

	// 반응을 실제로 시작했는지 (사망 등으로 건너뛴 경우 끝낼 것도 없음)
	bool bReacting = false;
};
