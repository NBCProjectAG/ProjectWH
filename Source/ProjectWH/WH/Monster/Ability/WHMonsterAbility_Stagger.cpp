#include "WHMonsterAbility_Stagger.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEffectApplied_Self.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WH/Monster/Shaman/WHShamanPoisonRain.h"

UWHMonsterAbility_Stagger::UWHMonsterAbility_Stagger()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	// 태그가 붙으면 발동, 빠지면 취소
	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"));
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::OwnedTagPresent;
	AbilityTriggers.Add(Trigger);
}

void UWHMonsterAbility_Stagger::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();

	// 사망·넉백 등 다른 반응 중이면 반응 없이 태그만 남긴다 (태그가 새 공격은 막는다)
	if (!Monster || !ASC || Monster->IsDead()
		|| ASC->HasAnyMatchingGameplayTags(Monster->GetHealthStaggerBlockedTags())
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	Monster->StopBlocking();

	// 낙하 시전이 멈춰 둔 AI는 시전을 취소한 경직 쪽에서 다시 켠다
	UBrainComponent* CastBrain = nullptr;
	if (auto* Rain = Monster->FindComponentByClass<UWHShamanPoisonRainComponent>())
	{
		CastBrain = Rain->CancelForStagger();
	}

	if (AAIController* AI = Cast<AAIController>(Monster->GetController()))
	{
		UBrainComponent* Brain = AI->GetBrainComponent();

		// 실행 중이던 AI만 나중에 재시작
		if (Brain && (Brain->IsRunning() || Brain == CastBrain))
		{
			bOwnsCastPause = Brain == CastBrain && Brain->IsPaused();
			StoppedBrain = Brain;
			Brain->StopLogic(TEXT("Stagger"));
		}

		AI->StopMovement();
	}

	// BT 밖에서 실행된 근접 공격도 취소
	if (const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(Monster->GetMeleeAbilityClass()))
	{
		if (Spec->IsActive())
		{
			ASC->CancelAbilityHandle(Spec->Handle);
		}
	}
// 능력 취소로 끝나지 않은 조준이나 시전 모션까지 정리

	Monster->InterruptAttackMontages();

	if (UCharacterMovementComponent* Movement = Monster->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}

	PlayReaction(Monster, ASC);
	bReacting = true;

	// 경직 중에 경직이 또 걸리면(연타) 태그는 그대로라 재발동이 없다 → 새 경직 GE마다 반응을 다시 튼다
	FGameplayTagRequirements GrantedTagRequirements;
	GrantedTagRequirements.RequireTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
	UAbilityTask_WaitGameplayEffectApplied_Self* WaitReapplied = UAbilityTask_WaitGameplayEffectApplied_Self::WaitGameplayEffectAppliedToSelf(
		this, FGameplayTargetDataFilterHandle(), FGameplayTagRequirements(), FGameplayTagRequirements(), FGameplayTagRequirements(), GrantedTagRequirements);
	WaitReapplied->OnApplied.AddDynamic(this, &UWHMonsterAbility_Stagger::OnStaggerReapplied);
	WaitReapplied->ReadyForActivation();
}

void UWHMonsterAbility_Stagger::OnStaggerReapplied(AActor* Source, FGameplayEffectSpecHandle SpecHandle, FActiveGameplayEffectHandle ActiveHandle)
{
	AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();

	// 한 프레임에 반응은 한 번: 발동시킨 GE의 적용 알림도 발동 직후 같은 프레임에 오고, 경직 여러 개가 한 번에 붙기도 한다.
	// 그 밖엔 발동 때와 같은 조건: 사망·넉백 등 다른 반응 중이면 건너뛴다
	if (GFrameCounter == LastReactionFrame || !Monster || !ASC || Monster->IsDead() || ASC->HasAnyMatchingGameplayTags(Monster->GetHealthStaggerBlockedTags()))
	{
		return;
	}

	PlayReaction(Monster, ASC);
}

void UWHMonsterAbility_Stagger::PlayReaction(AWHMonsterCharacterBase* Monster, UAbilitySystemComponent* ASC)
{
	// 반응 길이·세기 = 남은 시간이 가장 긴 경직 GE의 시간과 레벨(세기 단계, 0 = 몬스터 기본값)
	float Duration = 0.0f;
	int32 ImpulseLevel = 0;
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(
		FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"))));
	const float WorldTime = Monster->GetWorld()->GetTimeSeconds();
	for (const FActiveGameplayEffectHandle& EffectHandle : ASC->GetActiveEffects(Query))
	{
		const FActiveGameplayEffect* Effect = ASC->GetActiveGameplayEffect(EffectHandle);
		if (Effect && Effect->GetTimeRemaining(WorldTime) > Duration)
		{
			Duration = Effect->GetTimeRemaining(WorldTime);
			ImpulseLevel = FMath::RoundToInt(Effect->Spec.GetLevel());
		}
	}

	const float ImpulseStrength = ImpulseLevel > 0
		? GetDefault<UWHCombatSettings>()->GetStaggerImpulse(ImpulseLevel)
		: -1.0f;
	Monster->SetStaggerVisual(true, Duration, ImpulseStrength);
	LastReactionFrame = GFrameCounter;

	UE_LOG(LogTemp, Log, TEXT("[MonsterStagger] %s reaction: %.2f seconds, level %d"), *GetNameSafe(Monster), Duration, ImpulseLevel);
}

void UWHMonsterAbility_Stagger::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
	UBrainComponent* Brain = StoppedBrain.Get();
	StoppedBrain.Reset();
	const bool bWasReacting = bReacting;
	bReacting = false;
	const bool bResumeCastPause = bOwnsCastPause;
	bOwnsCastPause = false;

	if (bWasReacting && Monster && !Monster->IsActorBeingDestroyed())
	{
		Monster->SetStaggerVisual(false, 0.0f);

		// 같은 AI를 계속 쓰고, 죽지 않았고, 다른 반응(넉백 등)이 AI를 잡고 있지 않을 때만 복귀
		const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
		const AAIController* AI = Cast<AAIController>(Monster->GetController());
		if (!Monster->IsDead() && IsValid(Brain) && AI && AI->GetBrainComponent() == Brain
			&& !(ASC && ASC->HasAnyMatchingGameplayTags(Monster->GetHealthStaggerBlockedTags())))
		{
			// 시전의 일시정지는 재시작만으로 풀리지 않아 먼저 해제
			if (bResumeCastPause && Brain->IsPaused())
				Brain->ResumeLogic(TEXT("Stagger ended after shaman cast"));
			Brain->RestartLogic();
		}

		UE_LOG(LogTemp, Log, TEXT("[MonsterStagger] %s ended"), *GetNameSafe(Monster));
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
