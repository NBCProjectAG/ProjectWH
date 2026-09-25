#include "WHAbility_BasicAttack.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHProjectile.h"
#include "WH/Combat/WHCombatStatics.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

UWHAbility_BasicAttack::UWHAbility_BasicAttack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	ParryTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);

	// Mutual exclusion with Dash/Dodge: can't attack while dashing, dodging, or already mid-attack
	AbilityTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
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

	// Turn character to face camera aim direction (홱 돌기)
	if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			FVector CamLoc;
			FRotator CamRot;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			Character->SetActorRotation(FRotator(0.0f, CamRot.Yaw, 0.0f));
		}
	}

	// Determine if target is in melee range or ranged
	FHitResult MeleeHit;
	const bool bIsMelee = CheckMeleeTarget(MeleeHit);

	if (bIsMelee)
	{
		PerformMeleeAttack(MeleeHit);
	}
	else
	{
		PerformRangedAttack();
	}

	// Play montage if assigned
	UAnimMontage* MontageToPlay = bIsMelee ? MeleeMontage : RangedMontage;
	if (MontageToPlay)
	{
		UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("BasicAttackMontageTask"),
			MontageToPlay
		);
		MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
		MontageTask->ReadyForActivation();
	}
	else
	{
		// If no montage is configured yet, complete ability immediately so next attack can fire
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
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

	const FVector Start = Character->GetActorLocation();
	const FVector Forward = Character->GetActorForwardVector();
	const FVector End = Start + (Forward * MeleeRange);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);
	QueryParams.bTraceComplex = false;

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
		FWHCombatStatics::TryApplyParryStagger(TargetASC, CheckTag, StaggerSpec, TargetActor);
	}

	// Apply melee physical damage
	const FGameplayTag MeleeTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee"), false);
	ApplyDamageToTarget(TargetActor, MeleeTag);
}

void UWHAbility_BasicAttack::PerformRangedAttack()
{
	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_BasicAttack] Ranged magic energy bolt fired"));

	// Projectiles are spawned on the server authority
	if (!HasAuthority(&CurrentActivationInfo) || !ProjectileClass)
	{
		return;
	}

	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character)
	{
		return;
	}

	UWorld* World = Character->GetWorld();
	if (!World)
	{
		return;
	}

	FVector SpawnLocation;
	FRotator SpawnRotation;
	if (!ComputeProjectileSpawnTransform(SpawnLocation, SpawnRotation))
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (AWHProjectile* Projectile = World->SpawnActor<AWHProjectile>(ProjectileClass, SpawnLocation, SpawnRotation, SpawnParams))
	{
		Projectile->SetDamageEffectClass(DamageEffectClass);
		Projectile->SetStaggerEffectClass(StaggerEffectClass);
	}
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
