#include "WHAbility_Dodge.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Combat/WHCombatStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

UWHAbility_Dodge::UWHAbility_Dodge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	InvulnerableTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);
	DodgeableTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Dodgeable"), false);

	// Mutual exclusion with BasicAttack/Dash: can't dodge while attacking, dashing, or already mid-dodge
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dodge"), false));
	SetAssetTags(Tags);
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	// Auto-granted/removed by the engine for the exact duration the ability is active (start of ActivateAbility to EndAbility)
	ActivationOwnedTags.AddTag(InvulnerableTag);
	// Skill1 캐스팅과 기본 공격 콤보는 회피로 끊을 수 있다. Skill2 조준만 State.Attacking.Locked로 막는다
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking.Locked"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
}

void UWHAbility_Dodge::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWHCharacter* Character = GetWHCharacterFromActorInfo();

	// Check if this dodge was timed with a dodgeable enemy telegraph (Perfect Dodge)
	if (CheckPerfectDodgeWindow())
	{
		ApplyPerfectDodgeReward();
	}

	// Standing still: play the idle dodge montage (root motion moves the character)
	UAnimMontage* MontageToPlay = DodgeMontage;
	const bool bStandingStill = Character && IdleDodgeMontage && Character->GetVelocity().Size2D() < IdleSpeedThreshold;
	if (bStandingStill)
	{
		MontageToPlay = IdleDodgeMontage;
	}

	// Apply dodge roll launch impulse
	if (Character && !bStandingStill)
	{
		FVector DodgeDir = Character->GetVelocity().GetSafeNormal2D();
		if (DodgeDir.IsNearlyZero())
		{
			DodgeDir = Character->GetActorForwardVector();
		}
		Character->LaunchCharacter(DodgeDir * DodgeImpulse, true, false);
	}

	if (MontageToPlay)
	{
		UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("DodgeMontageTask"),
			MontageToPlay
		);
		MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Dodge::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->ReadyForActivation();

		// Moving dodge: the owning client decides the run exit; EndAbility replicates it to the server
		if (!bStandingStill && ActorInfo->IsLocallyControlled() && Character)
		{
			Character->GetWorldTimerManager().SetTimer(
				RunExitTimerHandle, this, &UWHAbility_Dodge::CheckRunExit, 1.0f / 30.0f, true, RunExitStartTime);
		}
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UWHAbility_Dodge::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		Character->GetWorldTimerManager().ClearTimer(RunExitTimerHandle);
	}

	// Invulnerability tag is cleaned up automatically by the engine (ActivationOwnedTags) on EndAbility
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_Dodge::CheckRunExit()
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character || Character->GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero())
	{
		return;
	}

	// Stop with our own blend first; ending the ability alone would use the montage's default blend-out
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->CurrentMontageStop(RunExitBlendTime);
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

bool UWHAbility_Dodge::CheckPerfectDodgeWindow() const
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const FGameplayTag CheckTag = FWHCombatStatics::ResolveTag(DodgeableTelegraphTag, TEXT("State.Monster.Telegraph.Dodgeable"));

	if (!Character || !CheckTag.IsValid())
	{
		return false;
	}

	UWorld* World = Character->GetWorld();
	if (!World)
	{
		return false;
	}

	TArray<FOverlapResult> OverlapResults;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);

	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(DetectionRadius);

	const bool bHasOverlaps = World->OverlapMultiByChannel(
		OverlapResults,
		Character->GetActorLocation(),
		FQuat::Identity,
		ECC_Pawn,
		SphereShape,
		QueryParams
	);

	if (bHasOverlaps)
	{
		for (const FOverlapResult& Overlap : OverlapResults)
		{
			if (AActor* Enemy = Overlap.GetActor())
			{
				if (UAbilitySystemComponent* EnemyASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy))
				{
					if (EnemyASC->HasMatchingGameplayTag(CheckTag))
					{
						return true;
					}
				}
			}
		}
	}

	return false;
}

void UWHAbility_Dodge::ApplyPerfectDodgeReward()
{
	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_Dodge] Perfect dodge triggered"));

	if (HasAuthority(&CurrentActivationInfo))
	{
		const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
		if (AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
		{
			WHPS->AddStat(EWHStatType::PerfectDodges);
		}
	}

	// Apply random stat boost buff if server
	if (HasAuthority(&CurrentActivationInfo) && PerfectDodgeBuffClass)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			FGameplayEffectSpecHandle BuffSpec = MakeOutgoingGameplayEffectSpec(PerfectDodgeBuffClass);
			if (BuffSpec.IsValid())
			{
				ASC->ApplyGameplayEffectSpecToSelf(*BuffSpec.Data.Get());
			}
		}
	}
}
