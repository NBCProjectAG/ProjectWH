#pragma once

#include "CoreMinimal.h"
#include "WHGameplayAbility.h"
#include "WHAbility_HitReact.generated.h"

class UAnimMontage;

/** 피격 반응 종류. Event.HitReact의 EventMagnitude로 보낸다 */
UENUM()
enum class EWHHitReactType : uint8
{
	Front,
	Back,
	Left,
	Right,
	Heavy,
	Air
};

/**
 * UWHAbility_HitReact
 * 맞은 플레이어의 피격 반응. 서버가 맞은 방향·세기를 정해 Event.HitReact로 발동하고(ServerInitiated), 본인 클라이언트도 같이 튼다.
 * 반응 중(State.HitReact)엔 회피를 포함한 모든 조작이 막힌다. 무적은 없어 연달아 맞으면 피해가 다 들어간다.
 * 반응할지(대쉬 중 무시, 공격 중 확률)는 AWHCharacter::ReactToHit이 정한다.
 */
UCLASS()
class PROJECTWH_API UWHAbility_HitReact : public UWHGameplayAbility
{
	GENERATED_BODY()

public:
	UWHAbility_HitReact();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> LightFrontMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> LightBackMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> LightLeftMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> LightRightMontage;

	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> HeavyMontage;

	/** 공중에서 맞았을 때 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact")
	TObjectPtr<UAnimMontage> AirMontage;

private:
	UAnimMontage* GetMontage(EWHHitReactType Type) const;
};
