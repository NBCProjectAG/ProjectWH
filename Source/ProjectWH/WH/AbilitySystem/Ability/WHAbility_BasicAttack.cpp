#include "WHAbility_BasicAttack.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Combat/WHCombatStatics.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "CollisionQueryParams.h"
#include "ProjectWH.h"

UWHAbility_BasicAttack::UWHAbility_BasicAttack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	ParryTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);

	// Mutual exclusion with Dash/Dodge: can't attack while dashing, dodging, or already mid-attack
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
	SetAssetTags(Tags);
	// .Locked also counts as State.Attacking (body turning, movement lock) but keeps Dodge from cancelling it
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking.Locked"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));

	bBlockActivationWhileFalling = true;
}

void UWHAbility_BasicAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// Check resource cost and cooldown
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// The body turns toward the camera on its own while State.Attacking is owned (AWHCharacter),
	// so the melee/ranged decision and the hit itself use the aim direction, not the body's facing.
	FHitResult MeleeHit;
	bIsMeleeAttack = CheckMeleeTarget(MeleeHit);
	bAttackPerformed = false;

	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack::ActivateAbility: bIsMelee=%d"), bIsMeleeAttack);

	UAnimMontage* MontageToPlay = bIsMeleeAttack ? MeleeMontage : RangedMontage;
	if (!MontageToPlay)
	{
		// No montage configured yet: stand in for its windup so the body still turns before the attack
		UAbilityTask_WaitDelay* WindupTask = UAbilityTask_WaitDelay::WaitDelay(this, NoMontageWindupSeconds);
		WindupTask->OnFinish.AddDynamic(this, &UWHAbility_BasicAttack::OnNoMontageWindupFinished);
		WindupTask->ReadyForActivation();
		return;
	}

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		TEXT("BasicAttackMontageTask"),
		MontageToPlay
	);
	MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
	MontageTask->ReadyForActivation();

	// The attack lands on the montage's notify frame, after the windup in which the body finishes turning
	const FGameplayTag AttackEventTag = FGameplayTag::RequestGameplayTag(
		bIsMeleeAttack ? TEXT("Event.Ability.MeleeHit") : TEXT("Event.Ability.LaunchProjectile"), false);
	UAbilityTask_WaitGameplayEvent* WaitAttackTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, AttackEventTag);
	WaitAttackTask->EventReceived.AddDynamic(this, &UWHAbility_BasicAttack::OnAttackEvent);
	WaitAttackTask->ReadyForActivation();
}

void UWHAbility_BasicAttack::OnAttackEvent(FGameplayEventData Payload)
{
	PerformAttack();
}

void UWHAbility_BasicAttack::OnNoMontageWindupFinished()
{
	PerformAttack();
	// Not replicated: the server starts a little later, and a replicated end from the client would
	// cut the server's own windup short before it spawns the projectile. Each side ends itself.
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UWHAbility_BasicAttack::PerformAttack()
{
	if (bAttackPerformed)
	{
		return;
	}
	bAttackPerformed = true;

	if (!bIsMeleeAttack)
	{
		PerformRangedAttack();
		return;
	}

	// The target may have moved during the windup; a miss here is a whiff
	FHitResult MeleeHit;
	if (CheckMeleeTarget(MeleeHit))
	{
		PerformMeleeAttack(MeleeHit);
	}
}

void UWHAbility_BasicAttack::OnMontageCompleted()
{
	if (!bAttackPerformed)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("BasicAttack: montage %s finished without an attack notify (%s) — add a WHAnimNotify_SendGameplayEvent to it"),
			*GetNameSafe(bIsMeleeAttack ? MeleeMontage.Get() : RangedMontage.Get()),
			bIsMeleeAttack ? TEXT("Event.Ability.MeleeHit") : TEXT("Event.Ability.LaunchProjectile"));
	}

	Super::OnMontageCompleted();
}

bool UWHAbility_BasicAttack::CheckMeleeTarget(FHitResult& OutHitResult) const
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character)
	{
		return false;
	}

	UWorld* World = Character->GetWorld();
	if (!World)
	{
		return false;
	}

	FVector AimLocation;
	FRotator AimRotation;
	GetAimViewPoint(AimLocation, AimRotation);

	const FVector Start = Character->GetActorLocation();
	const FVector Forward = FRotator(0.0f, AimRotation.Yaw, 0.0f).Vector();
	const FVector End = Start + (Forward * MeleeRange);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);
	QueryParams.bTraceComplex = false;

	// Allies are ignored (not just skipped) so one standing in front doesn't block the sweep from the enemy behind
	if (const AGameStateBase* GameState = World->GetGameState())
	{
		for (const APlayerState* PS : GameState->PlayerArray)
		{
			const AWHCharacter* Ally = PS ? PS->GetPawn<AWHCharacter>() : nullptr;
			if (Ally && Ally->GetTeamTag().IsValid() && Ally->GetTeamTag().MatchesTagExact(Character->GetTeamTag()))
			{
				QueryParams.AddIgnoredActor(Ally);
			}
		}
	}

	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(MeleeRadius);

	// Sweep forward for pawns/enemies
	const bool bHit = World->SweepSingleByChannel(
		OutHitResult,
		Start,
		End,
		FQuat::Identity,
		ECC_Pawn,
		SphereShape,
		QueryParams
	);

	return bHit && OutHitResult.GetActor() != nullptr;
}

void UWHAbility_BasicAttack::PerformMeleeAttack(const FHitResult& HitResult)
{
	AActor* TargetActor = HitResult.GetActor();
	if (!TargetActor)
	{
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_BasicAttack] Melee attack hit: %s"), *TargetActor->GetName());

	// Check for Parry Counter window on target
	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		const FGameplayTag CheckTag = FWHCombatStatics::ResolveTag(ParryTelegraphTag, TEXT("State.Monster.Telegraph.Parryable"));

		FGameplayEffectSpecHandle StaggerSpec;
		if (HasAuthority(&CurrentActivationInfo) && StaggerEffectClass)
		{
			StaggerSpec = MakeOutgoingGameplayEffectSpec(StaggerEffectClass);
		}
		if (FWHCombatStatics::TryApplyParryStagger(TargetASC, CheckTag, StaggerSpec, TargetActor) && HasAuthority(&CurrentActivationInfo))
		{
			const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
			if (AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
			{
				WHPS->AddStat(EWHStatType::ParriesSucceeded);
			}
		}
	}

	// Apply melee physical damage
	const FGameplayTag MeleeTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee"), false);
	ApplyDamageToTarget(TargetActor, MeleeTag);
}

void UWHAbility_BasicAttack::PerformRangedAttack()
{
	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_BasicAttack] Ranged magic energy bolt fired"));

	// Fan spread + ProjectileCount handled by the shared helper so the augment tree's projectile
	// count buff applies to basic attack the same way it does to Skill1/Skill2.
	SpawnFannedProjectiles(ProjectileClass, DamageEffectClass, StaggerEffectClass, GetAssetTags());
}

void UWHAbility_BasicAttack::ApplyDamageToTarget(AActor* TargetActor, const FGameplayTag& DamageTypeTag)
{
	// In dedicated server multiplayer, server applies damage to prevent duplicate execution from prediction
	if (!HasAuthority(&CurrentActivationInfo) || !DamageEffectClass || !TargetActor)
	{
		return;
	}

	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		// Invulnerable targets (e.g. mid-dodge) take no damage
		if (FWHCombatStatics::IsInvulnerable(TargetASC))
		{
			return;
		}

		FGameplayEffectSpecHandle DamageSpec = MakeOutgoingGameplayEffectSpec(DamageEffectClass);
		if (DamageSpec.IsValid())
		{
			if (DamageTypeTag.IsValid())
			{
				DamageSpec.Data->AddDynamicAssetTag(DamageTypeTag);
			}
			TargetASC->ApplyGameplayEffectSpecToSelf(*DamageSpec.Data.Get());
		}
	}
}
