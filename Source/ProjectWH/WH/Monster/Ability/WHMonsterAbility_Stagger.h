#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHMonsterAbility_Stagger.generated.h"

class AWHMonsterCharacterBase;
class UBrainComponent;

/**
 * UWHMonsterAbility_Stagger
 * 몬스터 경직 반응. State.Debuff.Staggered가 붙으면 발동하고 빠지면 끝난다 (서버 전용).
 * 경직을 거는 쪽은 경직 GE만 붙인다 (FWHCombatStatics::ApplyStagger). 시간은 그 GE의 지속시간.
 * 하던 공격·방어를 끊고 AI와 이동을 멈춘 뒤 상체 반응을 틀고, 끝나면 AI를 다시 켠다.
 * 경직 중에 경직이 또 걸리면(연타) 그때마다 상체 반응을 다시 튼다.
 * 일반 피해 경직 시간은 몬스터 본체의 피해 경직 지속시간에서 설정. 체력 구간 경직과는 별도.
 * 조준과 시전 몽타주도 중단하지만 이미 발사된 투사체나 생성된 독구름은 제거하지 않음.
 * 샤먼 시전이 멈춰 둔 AI도 인계받아 경직이 끝난 뒤 복귀. 사망하거나 다른 반응 중이면 복귀하지 않음.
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
	// 경직 중에 새 경직 GE가 붙음 → 반응을 다시 튼다
	UFUNCTION()
	void OnStaggerReapplied(AActor* Source, FGameplayEffectSpecHandle SpecHandle, FActiveGameplayEffectHandle ActiveHandle);

	// 남은 시간이 가장 긴 경직 GE로 상체 반응을 (다시) 튼다
	void PlayReaction(AWHMonsterCharacterBase* Monster, UAbilitySystemComponent* ASC);

	// 경직 때문에 멈춘 AI (끝날 때 이것만 다시 켠다)
	TWeakObjectPtr<UBrainComponent> StoppedBrain;

	// 반응을 실제로 시작했는지 (사망 등으로 건너뛴 경우 끝낼 것도 없음)
	bool bReacting = false;

	// 마지막으로 반응을 튼 프레임 (한 프레임에 경직이 여러 번 붙어도 반응은 한 번)
	uint64 LastReactionFrame = 0;

	// 샤먼 시전의 일시정지를 넘겨받았는지 기록
	// 재시작만으로 일시정지가 풀리지 않아 경직 종료 때 먼저 해제
	bool bOwnsCastPause = false;
};
