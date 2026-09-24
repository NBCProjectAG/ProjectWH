#include "WHAbility_Dodge.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

UWHAbility_Dodge::UWHAbility_Dodge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	InvulnerableTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);
	DodgeableTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Dodgeable"), false);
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
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();

	// Grant temporary invulnerability tag during dodge roll
	const FGameplayTag InvulnTag = InvulnerableTag.IsValid()
		? InvulnerableTag
		: FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);

	if (ASC && InvulnTag.IsValid())
	{
		ASC->AddLooseGameplayTag(InvulnTag);
	}

	// Check if this dodge was timed with a dodgeable enemy telegraph (Perfect Dodge)
	if (CheckPerfectDodgeWindow())
	{
		ApplyPerfectDodgeReward();
	}

	// Apply dodge roll launch impulse
	if (Character)
	{
		FVector DodgeDir = Character->GetVelocity().GetSafeNormal2D();
		if (DodgeDir.IsNearlyZero())
		{
			DodgeDir = Character->GetActorForwardVector();
		}
		Character->LaunchCharacter(DodgeDir * DodgeImpulse, true, false);
	}

	if (DodgeMontage)
	{
		UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("DodgeMontageTask"),
			DodgeMontage
		);
		MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Dodge::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->ReadyForActivation();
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
	// Clean up invulnerability tag when dodge ends for ANY reason (completed, interrupted, cancelled)
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		const FGameplayTag InvulnTag = InvulnerableTag.IsValid()
			? InvulnerableTag
			: FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);

		if (InvulnTag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(InvulnTag);
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UWHAbility_Dodge::CheckPerfectDodgeWindow() const
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const FGameplayTag CheckTag = DodgeableTelegraphTag.IsValid()
		? DodgeableTelegraphTag
		: FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Dodgeable"), false);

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
	UE_LOG(LogTemp, Log, TEXT("[UWHAbility_Dodge] >>> PERFECT DODGE TRIGGERED! <<<"));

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

void UWHAbility_Dodge::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHAbility_Dodge::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
