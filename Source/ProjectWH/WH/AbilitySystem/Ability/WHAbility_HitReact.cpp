#include "WHAbility_HitReact.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "WH/Characters/WHCharacter.h"

UWHAbility_HitReact::UWHAbility_HitReact()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;

	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.HitReact"), false));
	SetAssetTags(Tags);
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));
	// 반응 중엔 다시 맞지 않는다 (끝난 뒤 잠깐 더 무적은 EndAbility에서)
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false));

	// 끊기로 정해진 공격·스킬은 반응이 시작되며 끊는다 (서버와 본인 클라이언트 양쪽)
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));

	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = FGameplayTag::RequestGameplayTag(TEXT("Event.HitReact"), false);
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(Trigger);
}

void UWHAbility_HitReact::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	const EWHHitReactType Type = TriggerEventData
		? static_cast<EWHHitReactType>(FMath::Clamp(FMath::RoundToInt(TriggerEventData->EventMagnitude), 0, static_cast<int32>(EWHHitReactType::Air)))
		: EWHHitReactType::Front;
	UAnimMontage* Montage = GetMontage(Type);
	if (!Montage || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("HitReact"), Montage);
	Task->OnCompleted.AddDynamic(this, &UWHAbility_HitReact::OnMontageCompleted);
	Task->OnBlendOut.AddDynamic(this, &UWHAbility_HitReact::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &UWHAbility_HitReact::OnMontageInterrupted);
	Task->OnCancelled.AddDynamic(this, &UWHAbility_HitReact::OnMontageInterrupted);
	Task->ReadyForActivation();
}

UAnimMontage* UWHAbility_HitReact::GetMontage(EWHHitReactType Type) const
{
	switch (Type)
	{
	case EWHHitReactType::Back:  return LightBackMontage;
	case EWHHitReactType::Left:  return LightLeftMontage;
	case EWHHitReactType::Right: return LightRightMontage;
	case EWHHitReactType::Heavy: return HeavyMontage;
	case EWHHitReactType::Air:   return AirMontage ? AirMontage.Get() : HeavyMontage.Get();
	default:                     return LightFrontMontage;
	}
}

void UWHAbility_HitReact::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	// 피해 판정은 서버에서만 하므로 끝난 뒤 무적도 서버에만 둔다
	if (HasAuthority(&ActivationInfo))
	{
		if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
		{
			Character->GrantInvulnerability(PostHitInvulnerableTime);
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
