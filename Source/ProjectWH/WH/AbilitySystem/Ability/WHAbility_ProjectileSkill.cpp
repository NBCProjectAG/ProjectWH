#include "WHAbility_ProjectileSkill.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHProjectile.h"
#include "Engine/World.h"

UWHAbility_ProjectileSkill::UWHAbility_ProjectileSkill()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// Mutual exclusion with BasicAttack/Dash/Dodge: casting is treated as an attack action
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
}

void UWHAbility_ProjectileSkill::ActivateAbility(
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

	// Projectiles are spawned on the server authority
	if (HasAuthority(&CurrentActivationInfo) && ProjectileClass)
	{
		AWHCharacter* Character = GetWHCharacterFromActorInfo();
		UWorld* World = Character ? Character->GetWorld() : nullptr;

		FVector SpawnLocation;
		FRotator SpawnRotation;
		if (World && ComputeProjectileSpawnTransform(SpawnLocation, SpawnRotation))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = Character;
			SpawnParams.Instigator = Character;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			if (AWHProjectile* Projectile = World->SpawnActor<AWHProjectile>(ProjectileClass, SpawnLocation, SpawnRotation, SpawnParams))
			{
				Projectile->SetDamageEffectClass(DamageEffectClass);
				Projectile->SetSourceAbilityTags(AbilityTags);
			}
		}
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
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}
