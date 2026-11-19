#include "WHAbility_ProjectileSkill.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHProjectile.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "ProjectWH.h"

namespace
{
	const FName LaunchProjectileEventTagName(TEXT("Event.Ability.LaunchProjectile"));
}

UWHAbility_ProjectileSkill::UWHAbility_ProjectileSkill()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// Mutual exclusion with BasicAttack/Dash/Dodge: casting is treated as an attack action
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));

	// Skill1/Skill2 need an element (and its Skill1/Skill2 augment GEs) picked first; basic attack
	// doesn't depend on an element so it isn't gated by this.
	ActivationRequiredTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false));

	bBlockActivationWhileFalling = true;
}

void UWHAbility_ProjectileSkill::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	UE_LOG(LogProjectWHGAS, Log, TEXT("ProjectileSkill::ActivateAbility: ENTER (CastMontage=%s)"), *GetNameSafe(CastMontage));

	// Check resource cost and cooldown
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("ProjectileSkill::ActivateAbility: CommitAbility FAILED (cost/cooldown blocked)"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (CastMontage)
	{
		UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("SkillCastMontageTask"),
			CastMontage
		);
		MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_ProjectileSkill::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_ProjectileSkill::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_ProjectileSkill::OnMontageInterrupted);
		MontageTask->ReadyForActivation();

		// Projectile launch is deferred to a specific frame of the cast montage (see
		// WHAnimNotify_SendGameplayEvent) so windup VFX (e.g. a magic circle) can play first.
		const FGameplayTag LaunchTag = FGameplayTag::RequestGameplayTag(LaunchProjectileEventTagName, false);
		UAbilityTask_WaitGameplayEvent* WaitLaunchTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, LaunchTag);
		WaitLaunchTask->EventReceived.AddDynamic(this, &UWHAbility_ProjectileSkill::OnLaunchProjectileEvent);
		WaitLaunchTask->ReadyForActivation();
	}
	else
	{
		// No cast montage assigned (e.g. still in early testing) — stand in for its windup so the
		// body still turns toward the aim before launching.
		UAbilityTask_WaitDelay* WindupTask = UAbilityTask_WaitDelay::WaitDelay(this, NoMontageWindupSeconds);
		WindupTask->OnFinish.AddDynamic(this, &UWHAbility_ProjectileSkill::OnNoMontageWindupFinished);
		WindupTask->ReadyForActivation();
	}
}

void UWHAbility_ProjectileSkill::OnLaunchProjectileEvent(FGameplayEventData Payload)
{
	SpawnSkillProjectiles();

	// 쏜 뒤 남은 시전 동작은 후딜: 이동·대쉬·회피·점프 입력이 어빌리티를 끊는다 (AWHCharacter::CancelAttackInWindow).
	// 쏜 것이 시전자에 붙어 이어지는 기술(HoldAfterLaunchSeconds)은 끊기면 안 되니 제외한다.
	// 투사체는 서버만 만들므로 후딜 태그도 서버가 쏜 뒤에 붙여 본인 클라이언트로 복제한다.
	// 클라이언트가 먼저 후딜에 들어가 끊으면 서버가 쏘기 전에 같이 끊겨 투사체가 안 나간다
	if (HoldAfterLaunchSeconds <= 0.0f && HasAuthority(&CurrentActivationInfo))
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->SetLooseGameplayTagCount(FGameplayTag::RequestGameplayTag(TEXT("State.AttackRecovery"), false), 1, EGameplayTagReplicationState::TagOnly);
		}
	}
}

void UWHAbility_ProjectileSkill::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (HasAuthority(&ActivationInfo))
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->SetLooseGameplayTagCount(FGameplayTag::RequestGameplayTag(TEXT("State.AttackRecovery"), false), 0, EGameplayTagReplicationState::TagOnly);
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_ProjectileSkill::OnNoMontageWindupFinished()
{
	SpawnSkillProjectiles();
	if (HoldAfterLaunchSeconds > 0.0f)
	{
		UAbilityTask_WaitDelay* HoldTask = UAbilityTask_WaitDelay::WaitDelay(this, HoldAfterLaunchSeconds);
		HoldTask->OnFinish.AddDynamic(this, &UWHAbility_ProjectileSkill::EndAfterHold);
		HoldTask->ReadyForActivation();
		return;
	}
	EndAfterHold();
}

void UWHAbility_ProjectileSkill::EndAfterHold()
{
	// Not replicated: the server starts a little later, and a replicated end from the client would
	// cut the server's own windup short before it spawns the projectile. Each side ends itself.
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UWHAbility_ProjectileSkill::OnMontageCompleted()
{
	const float Remaining = LaunchTime + HoldAfterLaunchSeconds - GetWorld()->GetTimeSeconds();
	if (HoldAfterLaunchSeconds > 0.0f && Remaining > 0.0f)
	{
		UAbilityTask_WaitDelay* HoldTask = UAbilityTask_WaitDelay::WaitDelay(this, Remaining);
		HoldTask->OnFinish.AddDynamic(this, &UWHAbility_ProjectileSkill::EndAfterHold);
		HoldTask->ReadyForActivation();
		return;
	}
	Super::OnMontageCompleted();
}

void UWHAbility_ProjectileSkill::SpawnSkillProjectiles()
{
	LaunchTime = GetWorld()->GetTimeSeconds();

	if (!ProjectileClass)
	{
		return;
	}

	// Augment tree override (e.g. T1 red / T2 blue-big / T3 giant fireball) replaces the
	// ability's default ProjectileClass when the owning tree has one active. Abilities that
	// never override (e.g. basic attack) leave AugmentTreeTag unset, so this is skipped.
	TSubclassOf<AWHProjectile> SpawnClass = ProjectileClass;
	if (AugmentTreeTag.IsValid())
	{
		AWHCharacter* Character = GetWHCharacterFromActorInfo();
		if (UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr)
		{
			if (TSubclassOf<AActor> Override = AugmentComponent->GetActorOverride(AugmentTreeTag))
			{
				if (Override->IsChildOf(AWHProjectile::StaticClass()))
				{
					SpawnClass = TSubclassOf<AWHProjectile>(Override);
				}
			}
		}
	}

	SpawnFannedProjectiles(SpawnClass, DamageEffectClass, nullptr, GetAssetTags());
}
