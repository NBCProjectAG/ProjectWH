#include "WHAbility_BasicAttack.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHProjectile.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

UWHAbility_BasicAttack::UWHAbility_BasicAttack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	ParryTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);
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
		const FGameplayTag CheckTag = ParryTelegraphTag.IsValid()
			? ParryTelegraphTag
			: FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);

		if (CheckTag.IsValid() && TargetASC->HasMatchingGameplayTag(CheckTag))
		{
			// Boss telegraph parry window detected! Trigger parry counter
			UE_LOG(LogTemp, Log, TEXT("[UWHAbility_BasicAttack] >>> PARRY COUNTER TRIGGERED on %s! <<<"), *TargetActor->GetName());

			if (HasAuthority(&CurrentActivationInfo) && StaggerEffectClass)
			{
				FGameplayEffectSpecHandle StaggerSpec = MakeOutgoingGameplayEffectSpec(StaggerEffectClass);
				if (StaggerSpec.IsValid())
				{
					TargetASC->ApplyGameplayEffectSpecToSelf(*StaggerSpec.Data.Get());
				}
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

	// 1. Get Camera ViewPoint (Screen Center)
	FVector CameraLocation;
	FRotator CameraRotation;
	if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
	{
		PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}
	else
	{
		CameraLocation = Character->GetActorLocation() + FVector(0.0f, 0.0f, 50.0f);
		CameraRotation = Character->GetActorRotation();
	}

	// 2. Ensure character is facing camera aim direction (홱 돌기)
	Character->SetActorRotation(FRotator(0.0f, CameraRotation.Yaw, 0.0f));

	// 3. Find screen center target point via raycast
	const FVector TraceEnd = CameraLocation + (CameraRotation.Vector() * 10000.0f); // 100m raycast
	FHitResult CameraHit;
	FCollisionQueryParams TraceParams;
	TraceParams.AddIgnoredActor(Character);
	TraceParams.bTraceComplex = false;

	const bool bHit = World->LineTraceSingleByChannel(CameraHit, CameraLocation, TraceEnd, ECC_Visibility, TraceParams);
	const FVector TargetPoint = bHit ? CameraHit.ImpactPoint : TraceEnd;

	// 4. Calculate spawn location in front of newly oriented character
	const FVector SpawnLocation = Character->GetActorLocation() + (Character->GetActorForwardVector() * 80.0f) + FVector(0.0f, 0.0f, 40.0f);

	// 5. Aim vector toward screen center target point
	FVector AimDir = (TargetPoint - SpawnLocation).GetSafeNormal();
	if (FVector::DotProduct(AimDir, CameraRotation.Vector()) < 0.0f)
	{
		AimDir = CameraRotation.Vector();
	}
	const FRotator SpawnRotation = AimDir.Rotation();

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

void UWHAbility_BasicAttack::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHAbility_BasicAttack::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
