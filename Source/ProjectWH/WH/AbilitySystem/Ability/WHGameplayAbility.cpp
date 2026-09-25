#include "WHGameplayAbility.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

UWHGameplayAbility::UWHGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// Dead characters cannot activate any WH ability (BP subclasses may still add their own blocked tags)
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false));
}

AWHCharacter* UWHGameplayAbility::GetWHCharacterFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
}

AWHPlayerController* UWHGameplayAbility::GetWHPlayerControllerFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHPlayerController>(CurrentActorInfo->PlayerController.Get()) : nullptr;
}

UWHAbilitySystemComponent* UWHGameplayAbility::GetWHAbilitySystemComponentFromActorInfo() const
{
	return CurrentActorInfo ? Cast<UWHAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get()) : nullptr;
}

bool UWHGameplayAbility::ComputeProjectileSpawnTransform(
	FVector& OutSpawnLocation,
	FRotator& OutSpawnRotation,
	float ForwardOffset,
	float UpOffset,
	float TraceDistance) const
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

	// 1. Get camera viewpoint (screen center)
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
	const FVector TraceEnd = CameraLocation + (CameraRotation.Vector() * TraceDistance);
	FHitResult CameraHit;
	FCollisionQueryParams TraceParams;
	TraceParams.AddIgnoredActor(Character);
	TraceParams.bTraceComplex = false;

	const bool bHit = World->LineTraceSingleByChannel(CameraHit, CameraLocation, TraceEnd, ECC_Visibility, TraceParams);
	const FVector TargetPoint = bHit ? CameraHit.ImpactPoint : TraceEnd;

	// 4. Calculate spawn location in front of the newly-oriented character
	OutSpawnLocation = Character->GetActorLocation() + (Character->GetActorForwardVector() * ForwardOffset) + FVector(0.0f, 0.0f, UpOffset);

	// 5. Aim vector toward screen center target point
	FVector AimDir = (TargetPoint - OutSpawnLocation).GetSafeNormal();
	if (FVector::DotProduct(AimDir, CameraRotation.Vector()) < 0.0f)
	{
		AimDir = CameraRotation.Vector();
	}
	OutSpawnRotation = AimDir.Rotation();

	return true;
}

void UWHGameplayAbility::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHGameplayAbility::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
